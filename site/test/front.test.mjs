// What the front page takes from the applications, checked against their sources: what it says and the programs it shows
// (apps/front/story.h), and where each of them hangs (apps/kit/kit.h). What it draws is their cells.
import test from 'node:test';
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';

const read = path => readFileSync(new URL(`../../${path}`, import.meta.url), 'utf8');

const {storyOf, home} = await import('../pages.mjs');
const {PARTS} = await import('../parts.mjs');
const story = storyOf(read('apps/front/story.h'));

test('each program that hangs on the front is there, under the name it has in the Gallery', () => {
    const hung = story.stops.filter(stop => stop.kind === 'STOP_SCREEN' && !['studio', 'front'].includes(stop.piece) && !stop.piece.startsWith('parts/'));
    assert.ok(hung.length >= 3, 'the front shows exhibits');
    const order = read('apps/exhibits/ORDER').split('\n').map(s => s.trim());
    for (const {piece, heading} of hung) {
        assert.ok(order.includes(piece), `${piece} is an exhibit`);
        // Its name may be shorter here: PROMPTS is Prompt Materials.
        const title = read(`apps/exhibits/${piece}/feed.c`).match(/\.title = "([^"]+)"/)[1].toUpperCase();
        assert.ok(title.startsWith(heading.split(' ')[0].slice(0, 6)), `${title} is called ${heading}`);
    }
    assert.equal(story.stops.filter(stop => stop.piece === 'studio').length, 1);
});

test('the front hangs in a window of itself, once, where it goes from part to part by itself', () => {
    assert.equal(story.stops.filter(stop => stop.piece === 'front').length, 1);
    const page = read('site/src/js/front.mjs');
    assert.match(page, /id === 'front' \? this\.urls\.front/, 'the page runs its own program there');
    assert.match(page, /id === 'front' \? \['--tour'\]/, 'with --tour');
    assert.match(read('apps/front/page.c'), /!strcmp\(argv\[i\], "--tour"\)/);
    assert.doesNotMatch(home({story, feeds: []}), /gallery\/#front/, 'and the page names no Gallery exhibit for it');
});

test('each screen of components is put together from the looks that the components have', () => {
    const asked = story.stops.filter(stop => stop.piece?.startsWith('parts/')).map(stop => stop.piece.slice(6));
    assert.deepEqual(asked.filter(name => name !== 'example').sort(), Object.keys(PARTS).sort());
    // Where its "code" door leads is a group of the components' page.
    const page = read('apps/front/page.c');
    for (const name of Object.keys(PARTS)) assert.match(page, new RegExp(`\\{"${name}", "#[a-z]+"\\}`), name);
});

test('the front names every skill and guide there is for an agent', async () => {
    const {readdirSync} = await import('node:fs'), skills = readdirSync(new URL('../../skills', import.meta.url), {withFileTypes: true}).filter(d => d.isDirectory()).map(d => d.name);
    assert.deepEqual(story.ways.filter(w => w.from === 'FROM_SKILLS').map(w => w.label).sort(), skills.sort());
    for (const {label} of story.ways.filter(w => w.from === 'FROM_GUIDES')) assert.ok(read(label).length > 0, label);
});

test('it ends with the six doors and whose it is', () => {
    const html = home({story, feeds: []}), end = html.slice(html.indexOf('<section id="end"'));
    for (const door of ['gallery/', 'stage/', 'docs/', 'https://github.com/arf-io/argand', 'https://arf.io', 'docs/license/']) assert.ok(end.includes(`href="${door}"`), door);
    assert.match(end, /&copy; 2026(&ndash;20\d\d)? Damien Heiser and .*Augment Research Foundry.*with contributions by D\.L\.V\./);
});

test('the page says in text all that the program draws', () => {
    const feeds = [{ext: 'c', name: 'C', html: 'int main;'}];
    const html = home({story, feeds}), plain = html.replace(/&#39;|&rsquo;/g, "'").replace(/&amp;/g, '&').replace(/&lt;/g, '<').replace(/&gt;/g, '>').replace(/&quot;/g, '"');
    assert.equal(story.stops.length, [...read('apps/front/story.h').matchAll(/^     STOP_[A-Z]+, (?:NULL|\")/gm)].length);
    for (const stop of story.stops) assert.ok(plain.includes(stop.text), stop.text);
    for (const line of story.build) assert.ok(plain.includes(line), line);
    for (const way of story.ways) assert.ok(html.includes(`href="${way.url}"`), way.url);
    assert.equal([...html.matchAll(/<h1\b/g)].length, 1);
    assert.match(html, /id="feed-c"/);
});

test('under a stop are lines that run, and more about what it shows', () => {
    const source = read('apps/front/story.h'), under = story.stops.filter(stop => stop.sample);
    assert.equal(under.length, [...source.slice(source.indexOf('static const Sample samples[]')).matchAll(/^    \{"[^"]*", (?:NULL|"[A-Za-z]+"),$/gm)].length, 'each is read');
    assert.ok(under.length >= 20);
    const widest = Number(source.match(/SAMPLE_COLUMNS = (\d+)/)[1]), plain = home({story, feeds: []}).replace(/&amp;/g, '&').replace(/&lt;/g, '<').replace(/&gt;/g, '>').replace(/&quot;/g, '"').replace(/&#39;/g, "'");
    for (const {heading, sample} of under) {
        for (const line of sample.lines) assert.ok(line.length <= widest, `${heading}: ${line}`);
        assert.equal(Boolean(sample.made), sample.lines.length > 0, heading);
        if (sample.made === 'JSON') JSON.parse(sample.lines.join('\n'));          // front_samples runs it
        if (sample.made) assert.ok(plain.includes(sample.lines.join('\n')), heading);
        assert.ok(plain.includes(`${sample.title}: ${sample.text}`), heading);
        // A command to type is a program that the build makes, or a script that is here.
        if (sample.made === 'Shell') {
            const program = sample.lines[0].split(' ')[0], target = program.match(/^build-apps\/([a-z]+)\/([a-z-]+)$/);
            assert.ok(target ? read(`apps/${target[1]}/CMakeLists.txt`).includes(`add_executable(${target[2]} `) : read(program).startsWith('#!'), program);
        }
    }
});

test('every way from one part to the next is named, and there is one for each', () => {
    const page = read('apps/front/page.c'), table = page.match(/static const Passage passages\[[^\]]*\] = \{([\s\S]*?)\n\};/);
    assert.ok(table, 'the passages are a table');
    assert.equal([...table[1].matchAll(/^\s*\{/gm)].length, story.stops.length - 1);
});

test('the page reads the places of the exhibits where the program writes them', () => {
    const kit = read('apps/kit/kit.h'), front = read('site/src/js/front.mjs'), page = read('apps/front/page.c');
    const number = (text, name) => Number(text.match(new RegExp(`\\b${name} = (\\d+)`))[1]);
    assert.equal(number(front, 'SCREEN'), number(kit, 'ARGAND_KIT_SCREEN_NUMBERS'));
    const head = Number(page.match(/float numbers\[(\d+) \+ MAX_SCREENS \* ARGAND_KIT_SCREEN_NUMBERS\]/)[1]);
    assert.equal(number(front, 'HEAD'), head);
    assert.equal(number(front, 'PLAYED'), head - 2);
    assert.equal(number(front, 'GLYPHS'), head - 1);
});

test('the page draws cells and nothing else', () => {
    const layers = read('site/src/js/layers.mjs'), exported = [...layers.matchAll(/^export (?:class|const|function) (\w+)/gm)].map(m => m[1]);
    assert.deepEqual(exported.sort(), ['CellLayer', 'LayerCanvas', 'cellPixels']);
    assert.equal([...layers.matchAll(/\.drawArrays\(/g)].length, 1, 'one way to draw: a grid of cells');
    assert.doesNotMatch(read('site/src/js/front.mjs'), /drawArrays|createShader|ARGAND_KIT_DRAWS/);
});
