// The page's side of web_page.py, which passes the one-use address on stdin.
import {readFileSync} from 'node:fs';
import assert from 'node:assert/strict';
import {launch} from '../../tools/gallery/chrome.mjs';

const address = readFileSync(0, 'utf8').trim();
if (!/^http:\/\/127\.0\.0\.1:\d+\/#t=[a-f0-9]{32}$/.test(address)) throw new Error('invalid address');
const browser = await launch({width: 800, height: 480, scale: 1});
try {
    const page = await browser.page('about:blank', {width: 800, height: 480});
    await page.call('Page.addScriptToEvaluateOnNewDocument', {source: `
        window.opened = []; window.given = []; window.asked = 0;
        HTMLAnchorElement.prototype.click = function () { opened.push([this.href, this.target, this.rel]); };
        navigator.clipboard.write = async items => {
            ++asked;
            for (const item of items) given.push(await (await item.getType('text/plain')).text());
        };
        navigator.clipboard.writeText = async text => { given.push(text); };
        document.execCommand = () => false;`});
    await page.goto(address);
    const cell = async (x, y) => page.evaluate(`(() => { const r = document.querySelector('canvas').getBoundingClientRect();
        return [r.left + (${x} + 0.5) * r.width / 40, r.top + (${y} + 0.5) * r.height / 12]; })()`);
    const look = () => page.evaluate("[document.querySelector('canvas').title, document.querySelector('canvas').style.cursor]");
    const over = async (x, y) => { await page.mouse('mouseMoved', ...await cell(x, y), {button: 'none'}); return look(); };
    const click = async (x, y, to = [x, y]) => {
        await page.mouse('mousePressed', ...await cell(x, y));
        await page.mouse('mouseReleased', ...await cell(...to));
        return page.evaluate('opened.splice(0)');
    };
    await page.waitFor("document.body.dataset.state === 'live'");
    await over(3, 0);
    await page.waitFor("document.querySelector('canvas').title !== ''");
    const A = 'https://example.org/a', B = 'https://example.org/b';
    assert.deepEqual(await over(5, 0), [A, 'pointer']);
    assert.deepEqual(await over(6, 0), [B, 'pointer']);
    assert.deepEqual(await over(1, 1), [A, 'pointer'], 'the second half of a wide glyph');
    assert.deepEqual(await over(1, 0), ['', '']);
    assert.deepEqual(await click(4, 0), [[A, '_blank', 'noopener noreferrer']]);
    assert.deepEqual(await click(4, 0, [7, 0]), [], 'a drag from one link to another opens neither');
    assert.deepEqual(await click(1, 0), []);
    // Copy: the browser's event, answered by the program, and nothing for nothing selected.
    const copy = kind => page.evaluate(`(() => { const e = new ClipboardEvent('${kind}', {clipboardData: new DataTransfer(), bubbles: true, cancelable: true});
        document.querySelector('textarea').focus(); document.querySelector('textarea').dispatchEvent(e); return e.defaultPrevented; })()`);
    assert.equal(await copy('copy'), true);
    assert.equal(await page.waitFor("given.length === 1 && given[0]"), 'ccccc');
    assert.equal(await copy('cut'), true);
    assert.equal(await page.waitFor("given.length === 2 && given[1]"), 'xxxxx');
    // A key the browser has no event for: Ctrl+Insert copies in the program, and the page passes the text on.
    await page.key('keyDown', {key: 'Insert', code: 'Insert', windowsVirtualKeyCode: 45, modifiers: 2});
    assert.equal(await page.waitFor("given.length === 3 && given[2]"), 'ccccc');
    assert.equal(await page.evaluate("document.body.dataset.violations"), '0');
    assert.deepEqual(page.logs.filter(l => /^(exception|error)/.test(l)), []);
    if (process.env.SHOT) await page.screenshot(process.env.SHOT);
    console.log('web page: links are shown and opened, and copies reach the browser');
} catch (error) {
    console.error(String(error.stack).replace(/([?#&](?:t|s)=)[a-f0-9]+/gi, '$1[redacted]'));
    process.exitCode = 1;
} finally {
    await browser.close();
}
