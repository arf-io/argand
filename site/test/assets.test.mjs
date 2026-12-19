// The pages ask for the script and the stylesheet by a hash of their content.
import test from 'node:test';
import assert from 'node:assert/strict';
import {ADDRESS, appPage, notFound, setAssetVersions} from '../pages.mjs';

test('the site is served from the root of argand.dev, and a missing page links back to that root', () => {
    assert.equal(ADDRESS, 'https://argand.dev/');
    const missing = notFound();
    assert.match(missing, /<a href="\/">front page<\/a>/);
    assert.match(missing, /<a href="\/docs\/">documentation<\/a>/);
    assert.ok(!missing.includes('github.io'), 'the page for a missing address names no other host');
});

test('a page names its script and stylesheet by the versions the build gives', () => {
    setAssetVersions({script: 'abc123', css: 'def456'});
    const studio = appPage('studio', {});
    assert.match(studio, /js\/site\.mjs\?v=abc123"/);
    assert.match(studio, /site\.css\?v=def456"/);
    assert.match(notFound(), /site\.css\?v=def456"/);
    setAssetVersions({script: 'zzz999', css: 'def456'});
    assert.match(appPage('studio', {}), /js\/site\.mjs\?v=zzz999"/);
    setAssetVersions();
    assert.match(appPage('studio', {}), /js\/site\.mjs"/);
    assert.match(notFound(), /site\.css"/);
});

test('every page names the whole version it was built from', async () => {
    const {readFileSync} = await import('node:fs');
    const {home, storyOf} = await import('../pages.mjs');
    const front = home({story: storyOf(readFileSync(new URL('../../apps/front/story.h', import.meta.url), 'utf8')), feeds: []});
    const version = /project\(Argand VERSION ([\d.]+)/.exec(readFileSync(new URL('../../CMakeLists.txt', import.meta.url), 'utf8'))[1];
    for (const html of [front, appPage('studio', {}), appPage('gallery', {exhibits: []}), notFound()]) {
        const footer = /<footer class="site">[\s\S]*?<\/footer>/.exec(html);
        if (footer) assert.ok(footer[0].includes(`/releases/tag/Argand-v${version}">Argand SDK ${version}</a>`), footer[0]);
    }
    assert.match(front, /<footer class="site">/);
});

test('only Argand Stage page may reach the font host; every other page reaches the site alone', () => {
    const policy = html => /http-equiv="Content-Security-Policy" content="([^"]*)"/.exec(html)[1];
    const connect = html => /connect-src ([^;]*)/.exec(policy(html))[1];
    assert.equal(connect(appPage('studio', {})), "'self' https://raw.githubusercontent.com");
    assert.equal(connect(appPage('gallery', {exhibits: []})), "'self'");
    assert.equal(connect(notFound()), "'self'");
    // Nothing else in any policy names a host.
    for (const html of [appPage('studio', {}), appPage('gallery', {exhibits: []}), notFound()])
        assert.equal(policy(html).replace('https://raw.githubusercontent.com', '').includes('http'), false);
});
