// A program of the kit links with one of two run loops: kit_app.c in a terminal or a window, kit_web.c in a page. What the
// first offers the second must offer too, or the page's program does not link, which a build shows only after minutes.
import test from 'node:test';
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';

const defined = name => {
    const text = readFileSync(new URL(`../../apps/kit/${name}`, import.meta.url), 'utf8');
    return new Set([...text.matchAll(/^(?!static)[A-Za-z][\w *]*?\b(argand_kit_\w+)\([^;{]*\)\s*\{/gm)].map(m => m[1]));
};

test('the page offers every function of the kit that a terminal program has', () => {
    const terminal = defined('kit_app.c'), page = defined('kit_web.c');
    assert.ok(terminal.size >= 8, `only ${terminal.size} functions found in kit_app.c`);
    assert.deepEqual([...terminal].filter(name => !page.has(name)), []);
});
