import test from 'node:test';
import assert from 'node:assert/strict';
import {readFileSync, readdirSync, existsSync} from 'node:fs';
import {fileURLToPath} from 'node:url';
import {DOCS, componentPage, componentsPage, docPage, docsIndex, livePictures} from '../pages.mjs';
import {LANGUAGES, withLook} from '../src/js/program.mjs';
import {renderMarkdown} from '../markdown.mjs';
import {decorateCode, searchIndex} from '../docs-html.mjs';
import {search, words, snippet} from '../src/js/docs-search.mjs';

const repo = fileURLToPath(new URL('../../', import.meta.url));
const all = DOCS.flatMap(g => g.pages.map(p => ({...p, group: g.name}))), pages = all.filter(p => p.source);
const render = page => {
    const r = renderMarkdown(readFileSync(repo + page.source, 'utf8'));
    page.heading = r.title ?? page.title;
    return {html: r.html, page: docPage(page, decorateCode(r.html), r.headings), headings: r.headings};
};
const count = (s, re) => (s.match(re) ?? []).length;

test('no two pages have one address', () => {
    const slugs = all.map(p => p.slug);
    assert.deepEqual(slugs.filter((slug, i) => slugs.indexOf(slug) !== i), []);
});

test('every page about an area is on the site', () => {
    const shown = new Set(pages.map(p => p.source));
    const missing = readdirSync(repo + 'docs/areas').filter(name => name.endsWith('.md') && !shown.has(`docs/areas/${name}`));
    assert.deepEqual(missing, []);
});

test('every documentation page has the landmarks, one h1 and an id on each outline heading', () => {
    for (const p of pages) {
        if (!existsSync(repo + p.source)) continue;
        const {page, headings} = render(p);
        assert.equal(count(page, /<h1[ >]/g), 1, `${p.slug}: one h1`);
        assert.equal(count(page, /<main class="dx-main" id="content"/g), 1, p.slug);
        assert.equal(count(page, /<header class="topbar"/g), 1);
        assert.equal(count(page, /<footer class="site"/g), 1);
        assert.ok(page.includes('<a class="skip" href="#content">'), p.slug);
        for (const label of ['Site', 'Documentation', 'Footer', 'Previous and next pages']) assert.ok(page.includes(`aria-label="${label}"`), `${p.slug}: ${label}`);
        for (const h of headings) {
            assert.ok(page.includes(`id="${h.id}"`), `${p.slug}: id ${h.id}`);
            if (headings.length >= 2) assert.ok(page.includes(`<a href="#${h.id}">`), `${p.slug}: outline ${h.id}`);
        }
        assert.equal(page.includes('class="dx-toc"'), headings.length >= 2, p.slug);
    }
});

test('the policy allows no inline script or style, so the pages carry none', () => {
    for (const html of [docsIndex(), ...pages.slice(0, 6).map(p => render(p).page)]) {
        assert.ok(!/<script(?![^>]*\ssrc=)/.test(html), 'inline script');
        assert.ok(!/<style/.test(html), 'style element');
        assert.ok(!/\sstyle="/.test(html), 'style attribute');
        assert.ok(!/\son[a-z]+="/i.test(html), 'event handler attribute');
    }
});

test('previous and next follow the DOCS order, with none before the first or after the last', () => {
    const first = render(all[0]).page, last = render(all.at(-1)).page, mid = render(all[1]).page;
    assert.ok(!first.includes('class="dx-prev"'));
    assert.ok(first.includes(`href="../../docs/${all[1].slug}/" rel="next"`));
    assert.ok(!last.includes('class="dx-next"'));
    assert.ok(last.includes(`href="../../docs/${all.at(-2).slug}/" rel="prev"`));
    assert.ok(mid.includes(`href="../../docs/${all[0].slug}/" rel="prev"`) && mid.includes(`href="../../docs/${all[2].slug}/" rel="next"`));
});

test('the docs index is a card grid, one card per page, and no table', () => {
    const html = docsIndex();
    // The components have an index of their own, with a picture of each.
    assert.equal(count(html, /class="dx-card"/g), all.filter(p => !p.component).length);
    assert.equal(count(html, /<section class="dx-section"/g), DOCS.length);
    assert.ok(!html.includes('<table'));
    assert.ok(!html.includes('class="dx-toc"'));
});

test('exactly one page is marked current in the sidebar', () => {
    const html = render(pages[3]).page;
    const nav = html.slice(html.indexOf('id="dx-nav"'), html.indexOf('</nav>', html.indexOf('id="dx-nav"')));
    assert.equal(count(nav, /aria-current="page"/g), 1);
    assert.ok(nav.includes(`href="../../docs/${pages[3].slug}/" aria-current="page"`));
});

test('search finds a page by title, a section by heading and a paragraph by its words', () => {
    const index = searchIndex(pages.filter(p => existsSync(repo + p.source)).map(p => ({slug: p.slug, title: p.title, group: p.group, html: render(p).html})));
    assert.equal(search(index, 'quickstart')[0].page.p, 'quickstart');
    const scene = search(index, 'scene documents');
    assert.equal(scene[0].page.p, 'scene');
    const deep = search(index, 'triggers schedules');
    assert.ok(deep.length > 0 && deep.every(h => h.score > 0));
    assert.deepEqual(search(index, ''), []);
    assert.deepEqual(search(index, 'zzzqqqxxnotaword'), []);
    // A hit with a heading links to a real id on its page.
    for (const hit of search(index, 'install')) {
        if (!hit.id) continue;
        const html = render(pages.find(p => p.slug === hit.page.p)).page;
        assert.ok(html.includes(`id="${hit.id}"`), `${hit.page.p}#${hit.id}`);
    }
    assert.ok(search(index, 'a', 5).length <= 5);
});

test('search helpers: words split on punctuation, snippet centres on the first hit', () => {
    assert.deepEqual(words('argand_tree, API!'), ['argand_tree', 'api']);
    const text = 'x'.repeat(300) + ' needle ' + 'y'.repeat(300);
    assert.ok(snippet(text, ['needle']).includes('needle'));
    assert.ok(snippet(text, ['needle']).startsWith('… '));
});

// A component as site/components.mjs reads it, small enough to write here.
const bar = {name: 'Meter', slug: 'progress-bar', group: 'Controls', what: 'A bar filled to a value.', words: [], looks: [
    {name: 'Plain', slug: 'plain', title: 'Meter', columns: 32, rows: 8, steps: [{op: 'progress', id: 'plain', value: 40}]},
    {name: 'Full "up"', slug: 'full', title: 'Full "up"', columns: 40, rows: 9, steps: [{op: 'progress', id: 'full', value: 100, label: 'a\\b "c" `d`'}]},
]};
const vocabulary = {look: {op: 'look', kind: 'command', help: '', fields: [{name: 'glyphs', type: 'choice', choices: ['as-drawn', 'half-block']}]},
    progress: {op: 'progress', kind: 'element', help: 'A bar.', fields: [{name: 'value', type: 'number', help: 'How full.', required: true}]}};

test('a component page runs it, shows every look, the code in every language and the settings', () => {
    const html = componentPage(bar, vocabulary);
    assert.equal(count(html, /<canvas/g), 1);
    assert.ok(html.includes('data-component="looks.json"'));
    assert.equal(count(html, /data-pick="/g), 2);
    for (const {id} of LANGUAGES) assert.equal(count(html, new RegExp(`data-code="${id}"`, 'g')), 1, id);
    assert.ok(html.includes('<h3 id="progress">') && html.includes('How full.'));
    assert.ok(!/<(img|video|source)\b/.test(html), 'a recording');
    const index = componentsPage([bar]);
    assert.equal(count(index, /data-live="look"/g), 1);
    assert.ok(!/<(img|video|source)\b/.test(index), 'a recording');
});

test('a live picture names a look that is there, and nothing else', () => {
    const assets = new Set(), one = livePictures('look progress-bar/full', '../../', [bar], assets);
    assert.equal(count(one, /data-live="look"/g), 1);
    assert.ok(one.includes('data-look="full"') && one.includes('href="../../docs/progress-bar/#full"'));
    const row = livePictures('look progress-bar, scene examples/a.json', '../../', [bar], assets);
    assert.equal(count(row, /<figure/g), 2);
    assert.ok(row.startsWith('<div class="cx-row">') && assets.has('examples/a.json'));
    for (const wrong of ['look progress-bar/none', 'look none', 'video a.mp4', '']) assert.throws(() => livePictures(wrong, '../../', [bar], assets), Error, wrong);
});

test('the code of a look holds its commands in every language, and a chosen look is one command more', () => {
    for (const look of bar.looks) for (const {id, write} of LANGUAGES) {
        const text = write(look);
        assert.ok(text.includes(String(look.columns)) && text.includes(String(look.rows)), `${id}: the size`);
        assert.ok(!/undefined|\[object/.test(text), id);
    }
    assert.deepEqual(JSON.parse(LANGUAGES[0].write(bar.looks[1])).steps, bar.looks[1].steps);
    assert.deepEqual(withLook(bar.looks[0].steps, {}), bar.looks[0].steps);
    assert.deepEqual(withLook(bar.looks[0].steps, {glyphs: 'braille', colors: 'tidal', made: 'desert'}).at(-1), {op: 'look', glyphs: 'braille', colors: 'tidal', made: 'desert'});
    // The C runtime is told of the libraries that the commands need, and of no others.
    const c = steps => LANGUAGES.find(l => l.id === 'c').write({title: 'T', columns: 8, rows: 4, steps}).split('\n#include')[0];
    assert.equal(c([{op: 'progress'}]), '#define ARGAND_APP_IMPLEMENTATION');
    assert.equal(c([{op: 'mesh'}, {op: 'model-view'}]), '#define ARGAND_APP_SPATIAL\n#define ARGAND_APP_IMPLEMENTATION');
});
