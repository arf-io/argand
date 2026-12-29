// Drive headless Chrome over the DevTools protocol with Node's own
// WebSocket: no packages. CHROME names the browser binary.
//
//     node tools/gallery/chrome.mjs -- node --test gallery/test/*.test.mjs
//
// starts one browser, runs the command, and ends the browser: every launch() in it, in any process, is then a context
// of its own in that one (ARGAND_BROWSER_AT says where it is). Without it each launch() starts a browser.
import {spawn} from 'node:child_process';
import {existsSync, mkdtempSync, readFileSync, readdirSync, realpathSync, writeFileSync} from 'node:fs';
import {rm} from 'node:fs/promises';
import {availableParallelism, homedir, loadavg, tmpdir, userInfo} from 'node:os';
import {join} from 'node:path';
import {fileURLToPath} from 'node:url';

const INSTALLED = ['/usr/bin/google-chrome', '/usr/bin/chromium', '/usr/bin/chromium-browser'];
const SHELL = 'chrome-headless-shell';

// The headless shells that Playwright keeps, the newest first. A test's HOME is often a folder made for it: the
// person's own is asked for as well.
function shells() {
    const cache = process.platform === 'darwin' ? 'Library/Caches/ms-playwright' : '.cache/ms-playwright';
    const places = new Set([process.env.PLAYWRIGHT_BROWSERS_PATH, join(homedir(), cache), join(userInfo().homedir, cache)]);
    const found = [];
    for (const place of places) {
        if (!place || !existsSync(place)) continue;
        for (const name of readdirSync(place)) {
            const number = /^chromium_headless_shell-(\d+)$/.exec(name)?.[1];
            if (!number) continue;
            for (const inside of readdirSync(join(place, name))) {
                const path = join(place, name, inside, SHELL);
                if (existsSync(path)) found.push({number: Number(number), path});
            }
        }
    }
    return found.sort((a, b) => b.number - a.number).map(one => one.path);
}

// Never an application of macOS: that is the browser of whoever sits there, and it comes to the front and takes the
// keyboard at every start, headless or not. The headless shell has no window and no icon.
export function chromePath() {
    const found = [process.env.CHROME, ...INSTALLED, ...shells()].find(p => p && existsSync(p));
    const how = 'npx playwright install chromium-headless-shell gets one, or set CHROME to its binary';
    if (!found) throw new Error(`no headless browser found: ${how}`);
    if (/\.app\/Contents\/MacOS\//.test(realpathSync(found))) throw new Error(`${found} takes the keyboard from whoever sits here: ${how}`);
    return found;
}

// However this process ends, its browser ends too: the system closes the pipe, and who reads it ends that one browser.
// Nothing in here can do that when it is killed.
const GUARD = `const [pid, profile] = process.argv.slice(1);
process.on('SIGINT', () => {}); process.on('SIGHUP', () => {});
process.stdin.on('error', () => {}).on('close', () => {
    try { process.kill(Number(pid), 'SIGKILL'); } catch {}
    setTimeout(() => require('node:fs').rmSync(profile, {recursive: true, force: true, maxRetries: 10, retryDelay: 100}), 500);
}).resume();`;

function guard(child, profile) {
    const watch = spawn(process.execPath, ['-e', GUARD, String(child.pid), profile], {stdio: ['pipe', 'ignore', 'ignore'], detached: true});
    watch.on('error', () => {});
    watch.stdin.on('error', () => {});
    watch.unref();
    watch.stdin.unref();
    return watch;
}

// How much longer than usual a wait may take on this machine now. A machine with more work ready to run than
// it has processors gives each process that fraction of the time, so a wait that is long enough on a free
// machine is stretched by it: with 142 ready on 32 processors a browser's start ran past the minute it is
// given. This lengthens waits only, never a measurement, and is 1 on a machine that is not overcommitted (and
// on Windows, where the load reads as 0).
export function patience() {
    return Math.min(Math.max(loadavg()[0] / availableParallelism(), 1), 10);
}

// A browser that does not come up is started again, twice: a start can be lost to the machine and not to the
// browser, and the second finds the browser's files already read.
export async function launch(options = {}) {
    if (process.env.ARGAND_BROWSER_AT) return joined(process.env.ARGAND_BROWSER_AT, options);
    for (let attempt = 1; ; ++attempt) {
        try {
            return await launchOnce(options);
        } catch (error) {
            if (attempt === 3 || !error.startup) throw error;
            console.error(`chrome: start ${attempt} failed (${error.message.split('\n')[0].slice(0, 200)}); starting again`);
        }
    }
}

async function launchOnce(options) {
    const {width = 1600, height = 1000, scale = 2} = options;
    const executable = chromePath();
    const profile = mkdtempSync(join(tmpdir(), 'argand-chrome-'));
    const child = spawn(executable, [executable.endsWith(SHELL) ? '--headless' : '--headless=new', '--remote-debugging-port=0', `--user-data-dir=${profile}`,
                                       // Not the keychain of whoever runs this: where HOME is a folder made for the run there
                                       // is none, macOS asks for one in a window, and every page waits for the answer.
                                       '--use-mock-keychain', '--password-store=basic',
                                       // The headless shell reaches no graphics processor and gives a page no WebGL, unless it
                                       // may draw it with the processor. Without it the site takes its plain canvas, and what
                                       // waits for the other one's pictures waits for ever.
                                       '--enable-unsafe-swiftshader',
                                       '--no-first-run', '--no-default-browser-check', '--hide-scrollbars', '--mute-audio',
                                       `--window-size=${width},${height}`, `--force-device-scale-factor=${scale}`, 'about:blank'],
                        {stdio: ['ignore', 'ignore', 'pipe']});
    let spawnError;
    child.once('error', error => { spawnError = error; });
    const closed = new Promise(resolve => child.once('close', resolve));
    const watch = child.pid ? guard(child, profile) : null;
    let stderr = '';
    child.stderr.on('data', d => { stderr = (stderr + d).slice(-4096); });
    async function cleanUp() {
        // Browser helpers can still write profile files after the main process exits.
        // 'close' also waits for the stderr pipe inherited by those helpers.
        const forceExit = setTimeout(() => {
            child.kill('SIGKILL');
            child.stderr.destroy();
        }, 15000);
        try {
            await closed;
        } finally {
            clearTimeout(forceExit);
            watch?.kill('SIGKILL');                     // the browser has ended: its number may be another's soon
        }
        await rm(profile, {recursive: true, force: true, maxRetries: 10, retryDelay: 100});
    }
    const portFile = join(profile, 'DevToolsActivePort');
    const allowed = 60000 * patience();
    const deadline = performance.now() + allowed;
    let ws, at;
    try {
        while (!ws) {
            if (spawnError) throw spawnError;
            if (child.exitCode !== null || child.signalCode) {
                throw new Error(`Chrome exited during startup (${child.signalCode ?? child.exitCode}): ${stderr}`);
            }
            if (performance.now() >= deadline) throw new Error(`Chrome startup timed out after ${Math.round(allowed / 1000)} seconds: ${stderr}`);
            if (existsSync(portFile)) {
                const [port, path] = readFileSync(portFile, 'utf8').split('\n');
                if (port && path) ws = new WebSocket(at = `ws://127.0.0.1:${port}${path}`);
            }
            if (!ws) await new Promise(resolve => setTimeout(resolve, 50));
        }
        await new Promise((resolve, reject) => {
            const timer = setTimeout(() => reject(new Error('Chrome DevTools connection timed out')), deadline - performance.now());
            ws.onopen = () => { clearTimeout(timer); resolve(); };
            ws.onerror = () => { clearTimeout(timer); reject(new Error(`Chrome DevTools connection failed: ${stderr}`)); };
        });
    } catch (error) {
        child.kill('SIGKILL');
        await cleanUp();
        error.startup = true;
        throw error;
    }
    return driver(ws, {at, width, height, scale}, async send => {
        // Chrome can disconnect before acknowledging Browser.close.
        void send('Browser.close').catch(() => {});
        await cleanUp();
    });
}

// A context of its own in a browser that runs already: its pages share nothing with those of others, and closing it
// leaves the browser to them.
async function joined(at, {width = 1600, height = 1000, scale = 2}) {
    const ws = new WebSocket(at);
    await new Promise((resolve, reject) => {
        ws.onopen = resolve;
        ws.onerror = () => reject(new Error(`no browser answers at ARGAND_BROWSER_AT, ${at}`));
    });
    let context;
    const browser = driver(ws, {at, width, height, scale, context: () => context}, async send => {
        await send('Target.disposeBrowserContext', {browserContextId: context});
    });
    context = (await browser.send('Target.createBrowserContext', {disposeOnDetach: true})).browserContextId;
    return browser;
}

function driver(ws, {at, width, height, scale, context = () => undefined}, end) {
    let next = 0;
    const waiting = new Map(), listeners = [];
    ws.onmessage = m => {
        const msg = JSON.parse(m.data);
        if (msg.id !== undefined && waiting.has(msg.id)) {
            const {resolve, reject} = waiting.get(msg.id);
            waiting.delete(msg.id);
            msg.error ? reject(new Error(`${msg.error.message} ${msg.error.data ?? ''}`)) : resolve(msg.result);
        } else for (const l of listeners) l(msg);
    };
    const send = (method, params = {}, sessionId) => new Promise((resolve, reject) => {
        const id = ++next;
        // What is said to the browser as a whole is for this context alone.
        if (context() && /^Browser\.(setDownloadBehavior|grantPermissions|resetPermissions|setPermission)$/.test(method))
            params = {browserContextId: context(), ...params};
        waiting.set(id, {resolve, reject});
        ws.send(JSON.stringify({id, method, params, sessionId}));
    });
    const browser = {
        send, at,
        async page(url, {width: w = width, height: h = height} = {}) {
            const {targetId} = await send('Target.createTarget', {url: 'about:blank', ...(context() ? {browserContextId: context()} : {})});
            const {sessionId} = await send('Target.attachToTarget', {targetId, flatten: true});
            const call = (method, params) => send(method, params, sessionId);
            const logs = [];
            listeners.push(msg => {
                if (msg.sessionId !== sessionId) return;
                if (msg.method === 'Runtime.consoleAPICalled') logs.push(`${msg.params.type}: ${msg.params.args.map(a => a.value ?? a.description).join(' ')}`);
                if (msg.method === 'Runtime.exceptionThrown') logs.push(`exception: ${msg.params.exceptionDetails.exception?.description ?? msg.params.exceptionDetails.text}`);
                if (msg.method === 'Network.requestWillBeSent') logs.push(`request: ${msg.params.request.url.slice(0, 120)}`);
            });
            await call('Runtime.enable');
            await call('Page.enable');
            await call('Network.enable');
            await call('Emulation.setDeviceMetricsOverride', {width: w, height: h, deviceScaleFactor: scale, mobile: false});
            const page = {
                id: targetId, logs, call,
                async goto(target) {
                    await call('Page.navigate', {url: target});
                    await page.waitFor('document.body && document.body.dataset.ready', 60000);
                },
                async evaluate(expression) {
                    const r = await call('Runtime.evaluate', {expression, awaitPromise: true, returnByValue: true});
                    if (r.exceptionDetails) throw new Error(`page: ${r.exceptionDetails.exception?.description ?? r.exceptionDetails.text}`);
                    return r.result.value;
                },
                // The time allowed is for a free machine; see patience().
                async waitFor(expression, timeout = 20000) {
                    const end = Date.now() + timeout * patience();
                    for (;;) {
                        const v = await page.evaluate(expression).catch(() => undefined);
                        if (v) return v;
                        if (Date.now() > end) throw new Error(`timed out waiting for ${expression}; logs: ${logs.slice(-5).join(' | ')}`);
                        await new Promise(r => setTimeout(r, 50));
                    }
                },
                async screenshot(file, clip) {
                    const r = await call('Page.captureScreenshot', {format: 'png', captureBeyondViewport: false, ...(clip ? {clip: {...clip, scale: 1}} : {})});
                    writeFileSync(file, Buffer.from(r.data, 'base64'));
                },
                async key(type, params) { await call('Input.dispatchKeyEvent', {type, ...params}); },
                async mouse(type, x, y, extra = {}) { await call('Input.dispatchMouseEvent', {type, x, y, button: 'left', clickCount: 1, ...extra}); },
                async insertText(text) { await call('Input.insertText', {text}); },
                close: () => send('Target.closeTarget', {targetId}),
            };
            return page;
        },
        async close() {
            try {
                await end(send);
            } finally {
                ws.close();
            }
        },
    };
    return browser;
}

async function runWith(command) {
    const browser = await launch();
    try {
        const child = spawn(command[0], command.slice(1), {stdio: 'inherit', env: {...process.env, ARGAND_BROWSER_AT: browser.at}});
        for (const signal of ['SIGINT', 'SIGTERM', 'SIGHUP']) process.on(signal, () => child.kill(signal));
        return await new Promise((resolve, reject) => {
            child.once('error', reject);
            child.once('close', (code, signal) => resolve(signal ? 1 : code));
        });
    } finally {
        await browser.close();
    }
}

if (process.argv[1] && realpathSync(process.argv[1]) === fileURLToPath(import.meta.url)) {
    const command = process.argv.slice(process.argv[2] === '--' ? 3 : 2);
    if (!command.length) {
        console.error('use: node tools/gallery/chrome.mjs -- COMMAND...    one browser for all that COMMAND runs');
        process.exit(2);
    }
    process.exitCode = await runWith(command);
}
