// The PTY fixture passes the one-use loopback address on stdin.
import {readFileSync} from 'node:fs';
import {launch} from '../../tools/gallery/chrome.mjs';

const address = readFileSync(0, 'utf8').trim();
if (!/^http:\/\/127\.0\.0\.1:\d+\/#t=[a-f0-9]{32}$/.test(address)) throw new Error('invalid fixture address');
const browser = await launch();
try {
    const page = await browser.page('about:blank');
    await page.goto(address); // waits for the page to draw its first frame
    await page.evaluate("document.querySelector('textarea').focus()");
    await page.key('keyDown', {key: 'q', code: 'KeyQ', windowsVirtualKeyCode: 81});
    await page.waitFor("document.body.dataset.state !== 'live'");
} catch (error) {
    // CDP diagnostics can contain single-use URLs and session tokens.
    console.error(String(error.message).replace(/([?#&](?:t|s)=)[a-f0-9]+/gi, '$1[redacted]'));
    process.exitCode = 1;
} finally {
    await browser.close();
}
