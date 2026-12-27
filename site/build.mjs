#!/usr/bin/env node
// Build the Argand web site into dist-site/.
//
//   node site/build.mjs [sdk] [apps] [catalogue] [pages] [docs]   (default: the first four)
//
// sdk        the SDK for wasm32-wasi and the catalogue's module
//            (tools/gallery/build.mjs wasm)
// apps       apps/ for wasm32-wasi on that SDK: the front, the Gallery,
//            Argand Stage and the exhibit player as .wasm
// catalogue  the single-file catalogue and Workshop pages (tools/gallery)
// pages      everything a browser is served: the pages, the documentation
//            rendered from the repository's Markdown, scripts, styles
// docs       only the documentation (pages, search index, docs.css and its
//            scripts) into dist-site/, which needs no WebAssembly
//
// The result is static files with relative addresses, so it can be served
// from any path: `python3 -m http.server -d dist-site`, or any web server.
import {execFileSync} from 'node:child_process';
import {copyFileSync, existsSync, mkdirSync, readFileSync, readdirSync, rmSync, statSync, writeFileSync} from 'node:fs';
import {dirname, extname, join, posix, relative, resolve} from 'node:path';
import {fileURLToPath} from 'node:url';
import {createHash} from 'node:crypto';
import {escapeHtml, renderMarkdown} from './markdown.mjs';
import {highlight} from './src/js/highlight.mjs';
import {PALETTE, readComponents} from './components.mjs';
import {partsOf} from './parts.mjs';
import {decorateCode, guardAddresses, searchIndex, withinSite} from './docs-html.mjs';
import {ADDRESS, DOCS, home, storyOf, appPage, componentPage, componentsPage, docPage, docsIndex, livePictures, notFound, moved, cataloguePatch, setAssetVersions} from './pages.mjs';

const repo = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const at = (...p) => join(repo, ...p);
const out = (...p) => join(repo, 'dist-site', ...p);
const SOURCE = 'https://github.com/arf-io/argand';
const run = (cmd, args) => {
    console.log(`$ ${cmd} ${args.map(a => (a.startsWith(repo) ? relative(repo, a) || '.' : a)).join(' ')}`);
    execFileSync(cmd, args, {stdio: 'inherit', cwd: repo});
};
const jobs = process.env.ARGAND_JOBS ?? String(Math.max(2, (await import('node:os')).availableParallelism?.() ?? 4));
const write = (path, text) => { mkdirSync(dirname(path), {recursive: true}); writeFileSync(path, path.endsWith('.html') ? guardAddresses(text) : text); };
const copy = (from, to) => { mkdirSync(dirname(to), {recursive: true}); copyFileSync(from, to); };

function buildApps() {
    const install = at('build-gallery', 'install-wasi');
    if (!existsSync(install)) throw new Error('no wasm32-wasi SDK: run `node site/build.mjs sdk` first');
    run('cmake', ['-S', at('apps'), '-B', at('build-site', 'apps'), `-DCMAKE_TOOLCHAIN_FILE=${at('tools', 'wasi', 'toolchain.cmake')}`,
                  `-DCMAKE_PREFIX_PATH=${install}`, '-DCMAKE_BUILD_TYPE=Release']);
    run('cmake', ['--build', at('build-site', 'apps'), '-j', jobs]);
}

// ---- documentation ------------------------------------------------------

const MEDIA = new Set(['.png', '.webp', '.apng', '.gif', '.jpg', '.jpeg', '.svg', '.mp4']);
const bySource = new Map(DOCS.flatMap(group => group.pages).filter(page => page.source).map(page => [page.source, page]));

// Where a link written in `from` (a repository path) goes on the site,
// seen from a page `depth` directories below the site's root.
function resolveLink(href, from, depth, assets) {
    const own = withinSite(href, ADDRESS, '../'.repeat(depth));
    if (own !== href) return own;
    if (/^([a-z][a-z0-9+.-]*:|#|\/\/)/i.test(href)) return href;
    const [path, fragment = ''] = href.split('#');
    const target = posix.normalize(posix.join(posix.dirname(from), path)).replace(/\/$/, '');
    const up = '../'.repeat(depth);
    const hash = fragment ? `#${fragment}` : '';
    const doc = bySource.get(target) ?? bySource.get(posix.join(target, 'README.md'));
    if (doc) return `${up}docs/${doc.slug}/${hash}`;
    if (target.startsWith('..')) return href;
    const file = at(...target.split('/'));
    if (!existsSync(file)) return `${SOURCE}/blob/main/${target}${hash}`;
    if (statSync(file).isDirectory()) return `${SOURCE}/tree/main/${target}`;
    // What a program on a component's page is built with is there to take.
    if (MEDIA.has(extname(target).toLowerCase()) || posix.basename(target).startsWith('argand_app.')) {
        assets.add(target);
        return `${up}assets/${target}`;
    }
    return `${SOURCE}/blob/main/${target}${hash}`;
}

// Colour the code blocks the renderer left plain.
function colourCode(html) {
    return html.replace(/<pre><code class="language-([a-z0-9+#-]+)">([\s\S]*?)<\/code><\/pre>/g, (all, language, body) => {
        const text = body.replace(/&lt;/g, '<').replace(/&gt;/g, '>').replace(/&quot;/g, '"').replace(/&#39;/g, "'").replace(/&amp;/g, '&');
        return `<pre><code class="language-${language}">${highlight(text, language)}</code></pre>`;
    });
}

// The documentation's own stylesheet and scripts, named by a hash of their content like the rest.
// Returns the hashes for setAssetVersions.
const stampOf = data => createHash('sha256').update(data).digest('hex').slice(0, 12);
function buildDocsAssets() {
    const theme = readFileSync(at('site', 'src', 'js', 'theme.js'), 'utf8');
    const searchCode = readFileSync(at('site', 'src', 'js', 'docs-search.mjs'), 'utf8');
    let script = readFileSync(at('site', 'src', 'js', 'docs.mjs'), 'utf8');
    if (!script.includes("'./docs-search.mjs'")) throw new Error("docs.mjs no longer imports './docs-search.mjs'");
    script = script.replaceAll("'./docs-search.mjs'", `'./docs-search.mjs?v=${stampOf(searchCode)}'`);
    write(out('js', 'theme.js'), theme);
    write(out('js', 'docs-search.mjs'), searchCode);
    write(out('js', 'docs.mjs'), script);
    copy(at('site', 'src', 'docs.css'), out('docs.css'));
    copy(at('site', 'src', 'site.css'), out('site.css'));
    copy(at('apps', 'front', 'font', 'OFL.txt'), out('licences', 'alfa-slab-one.txt'));   // its terms ask for it beside the font
    return {css: stampOf(readFileSync(at('site', 'src', 'site.css'))), docsCss: stampOf(readFileSync(at('site', 'src', 'docs.css'))),
            docsScript: stampOf(script), theme: stampOf(theme)};
}

const readShelf = () => readComponents(at('build-site', 'apps', 'gallery', 'argand-play.wasm'));

async function buildDocs(assets, {components, vocabulary}) {
    const index = [];
    for (const group of DOCS)
        for (const page of group.pages) {
            const component = page.component && components.find(c => c.slug === page.slug);
            if (component) {
                write(out('docs', page.slug, 'index.html'), componentPage(component, vocabulary));
                write(out('docs', page.slug, 'looks.json'), JSON.stringify({palette: PALETTE, looks: component.looks}));
                index.push({slug: page.slug, title: page.title, group: 'Components', html: `<p>${escapeHtml(component.what)} ${escapeHtml(component.words.join(', '))}</p>${component.looks.map(l => `<p>${escapeHtml(l.name)}</p>`).join('')}`});
                continue;
            }
            if (page.all) { write(out('docs', page.slug, 'index.html'), componentsPage(components)); continue; }
            // `<!-- live: look bar-chart/equalizer -->` on a line of its own is that look, running.
            const pictures = [];
            const text = readFileSync(at(...page.source.split('/')), 'utf8').replace(/^<!-- live: (.+?) -->$/gm, (all, said) => `ARGANDLIVE${pictures.push(livePictures(said, '../../', components, assets)) - 1}.`);
            const rendered = renderMarkdown(text, {link: href => resolveLink(href, page.source, 2, assets)});
            page.heading = rendered.title ?? page.title;
            const html = colourCode(rendered.html).replace(/<p>ARGANDLIVE(\d+)\.<\/p>/g, (all, n) => pictures[n]);
            if (html.includes('ARGANDLIVE')) throw new Error(`${page.source}: a live picture is not on a line of its own`);
            index.push({slug: page.slug, title: page.title, group: group.name, html});
            write(out('docs', page.slug, 'index.html'), docPage(page, decorateCode(html), rendered.headings));
        }
    write(out('docs', 'index.html'), docsIndex());
    write(out('docs', 'search.json'), JSON.stringify(searchIndex(index)));
}

// ---- pages ---------------------------------------------------------------

// Where each program the pages run is built: the player is the Gallery's second program, and Argand Stage is built in
// apps/studio as argand-stage.
const built = name => name === 'play' ? at('build-site', 'apps', 'gallery', 'argand-play.wasm')
    : name === 'studio' ? at('build-site', 'apps', 'studio', 'argand-stage.wasm')
    : at('build-site', 'apps', name, `argand-${name}.wasm`);

async function buildPages() {
    for (const name of ['front', 'gallery', 'studio', 'play'])
        if (!existsSync(built(name)))
            throw new Error(`no ${relative(at(), built(name))}: run \`node site/build.mjs apps\` first`);
    rmSync(out(), {recursive: true, force: true});
    for (const name of ['front', 'gallery', 'studio', 'play'])
        copy(built(name), out('wasm', `${name}.wasm`));
    // Every program, script and the stylesheet is asked for by a hash of its
    // content, so a browser holding an earlier build asks again and never
    // runs one build's script against another build's program.
    const stamp = data => createHash('sha256').update(data).digest('hex').slice(0, 12);
    const programs = {};
    for (const name of ['front', 'gallery', 'studio', 'play']) programs[name] = stamp(readFileSync(out('wasm', `${name}.wasm`)));
    const script = (from, name, imports = {}, patch = text => text) => {
        let text = patch(readFileSync(from, 'utf8'));
        for (const [file, version] of Object.entries(imports)) {
            if (!text.includes(`'./${file}'`)) throw new Error(`${name} no longer imports './${file}'`);
            text = text.replaceAll(`'./${file}'`, `'./${file}?v=${version}'`);
        }
        write(out('js', name), text);
        return stamp(text);
    };
    const geometry = script(at('gallery', 'web', 'glyph-geometry.mjs'), 'glyph-geometry.mjs');
    const glyphs = script(at('gallery', 'web', 'glyphs.mjs'), 'glyphs.mjs', {'glyph-geometry.mjs': geometry});
    const canvas = script(at('gallery', 'web', 'canvas.mjs'), 'canvas.mjs', {'glyphs.mjs': glyphs});
    const clipboard = script(at('gallery', 'web', 'clipboard.mjs'), 'clipboard.mjs');
    const links = script(at('gallery', 'web', 'links.mjs'), 'links.mjs');
    const keys = script(at('gallery', 'web', 'keys.mjs'), 'keys.mjs');
    const pointers = script(at('gallery', 'web', 'pointers.mjs'), 'pointers.mjs');
    const files = script(at('site', 'src', 'js', 'files.mjs'), 'files.mjs');
    const painter = script(at('gallery', 'web', 'painter.mjs'), 'painter.mjs');
    const fetched = script(at('site', 'src', 'js', 'programs.mjs'), 'programs.mjs');
    const host = script(at('site', 'src', 'js', 'host.mjs'), 'host.mjs', {'canvas.mjs': canvas, 'clipboard.mjs': clipboard, 'keys.mjs': keys, 'links.mjs': links, 'files.mjs': files, 'painter.mjs': painter, 'pointers.mjs': pointers, 'programs.mjs': fetched});
    // The screens of components on the front page, which take the page's own host to put together.
    const shelf = await readShelf(), parts = JSON.stringify(partsOf(shelf.components));
    write(out('parts.json'), parts);
    programs.parts = stamp(parts);
    const layers = script(at('site', 'src', 'js', 'layers.mjs'), 'layers.mjs', {'glyphs.mjs': glyphs});
    const player = script(at('site', 'src', 'js', 'player.mjs'), 'player.mjs', {'host.mjs': host});
    const demo = script(at('site', 'src', 'js', 'demo.mjs'), 'demo.mjs');
    const front = script(at('site', 'src', 'js', 'front.mjs'), 'front.mjs',
                         {'programs.mjs': fetched, 'host.mjs': host, 'canvas.mjs': canvas, 'layers.mjs': layers, 'player.mjs': player, 'demo.mjs': demo});
    const downloads = script(at('site', 'src', 'js', 'downloads.mjs'), 'downloads.mjs');
    const heard = script(at('site', 'src', 'js', 'console.mjs'), 'console.mjs');
    const letters = script(at('site', 'src', 'js', 'letters.mjs'), 'letters.mjs');
    const site = script(at('site', 'src', 'js', 'site.mjs'), 'site.mjs', {'host.mjs': host, 'front.mjs': front, 'downloads.mjs': downloads, 'console.mjs': heard, 'demo.mjs': demo, 'letters.mjs': letters}, text => {
        if (!text.includes('/*VERSIONS*/{}')) throw new Error('site.mjs has no /*VERSIONS*/{} for the build to fill');
        if (!text.includes('/*SIZES*/{}')) throw new Error('site.mjs has no /*SIZES*/{} for the build to fill');
        return text.replace('/*VERSIONS*/{}', JSON.stringify(programs)).replace('/*SIZES*/{}', JSON.stringify(Object.fromEntries(['front', 'studio', 'play'].map(name => [name, statSync(out('wasm', `${name}.wasm`)).size]))));
    });
    // What the front page needs before its first picture, asked for before its script has been read.
    const ahead = {'js/glyph-geometry.mjs': geometry, 'js/glyphs.mjs': glyphs, 'js/canvas.mjs': canvas, 'js/files.mjs': files, 'js/painter.mjs': painter, 'js/host.mjs': host, 'js/layers.mjs': layers, 'js/player.mjs': player, 'js/programs.mjs': fetched,
                   'js/front.mjs': front, 'js/demo.mjs': demo, 'js/downloads.mjs': downloads, 'js/console.mjs': heard, 'js/letters.mjs': letters, 'wasm/front.wasm': programs.front};
    const coloured = script(at('site', 'src', 'js', 'highlight.mjs'), 'highlight.mjs'), written = script(at('site', 'src', 'js', 'program.mjs'), 'program.mjs');
    const live = script(at('site', 'src', 'js', 'live.mjs'), 'live.mjs', {'host.mjs': host, 'files.mjs': files, 'program.mjs': written, 'highlight.mjs': coloured}, text => {
        if (!text.includes('/*VERSIONS*/{}')) throw new Error('live.mjs has no /*VERSIONS*/{} for the build to fill');
        return text.replace('/*VERSIONS*/{}', JSON.stringify(programs));
    });
    setAssetVersions({script: site, live, ahead, ...buildDocsAssets()});

    const assets = new Set();
    const exhibits = readFileSync(at('apps', 'exhibits', 'ORDER'), 'utf8').split('\n').filter(id => /^[a-z][a-z0-9_]*$/.test(id));
    const feeds = [['C', 'c'], ['Rust', 'rs'], ['Go', 'go'], ['Python', 'py'], ['TypeScript', 'ts']]
        .filter(([, ext]) => existsSync(at('apps', 'exhibits', 'signal', `feed.${ext}`)))
        .map(([name, ext]) => ({name, ext, html: highlight(readFileSync(at('apps', 'exhibits', 'signal', `feed.${ext}`), 'utf8'), ext)}));
    const catalogue = JSON.parse(readFileSync(at('gallery', 'catalogue.json'), 'utf8'));
    const media = path => { assets.add(path); return `assets/${path}`; };
    write(out('index.html'), home({story: storyOf(readFileSync(at('apps', 'front', 'story.h'), 'utf8')), feeds}));
    write(out('gallery', 'index.html'), appPage('gallery', {exhibits}));
    write(out('stage', 'index.html'), appPage('studio', {}));
    write(out('studio', 'index.html'), moved('../stage/', {was: 'The Studio', now: 'Argand Stage'}));   // its address before the name
    write(out('404.html'), notFound());
    await buildDocs(assets, shelf);
    for (const path of assets) copy(at(...path.split('/')), out('assets', ...path.split('/')));

    for (const [page, slug] of [['Argand-Gallery.html', 'catalogue'], ['Argand-Workshop.html', 'workshop']]) {
        const file = at('dist', page);
        if (!existsSync(file)) { console.warn(`skipped ${slug}/: no dist/${page} (run \`node site/build.mjs catalogue\`)`); continue; }
        write(out(slug, 'index.html'), cataloguePatch(readFileSync(file, 'utf8')));
    }
    let bytes = 0, count = 0;
    const walk = dir => { for (const e of readdirSync(dir, {withFileTypes: true})) e.isDirectory() ? walk(join(dir, e.name)) : (bytes += statSync(join(dir, e.name)).size, count++); };
    walk(out());
    console.log(`dist-site: ${count} files, ${(bytes / 1024 / 1024).toFixed(1)} MiB`);
}

const steps = process.argv.slice(2);
for (const step of steps.length ? steps : ['sdk', 'apps', 'catalogue', 'pages']) {
    if (step === 'sdk') run('node', [at('tools', 'gallery', 'build.mjs'), 'wasm']);
    else if (step === 'apps') buildApps();
    else if (step === 'catalogue') run('node', [at('tools', 'gallery', 'build.mjs'), 'pages']);
    else if (step === 'pages') await buildPages();
    else if (step === 'docs') {
        rmSync(out('docs'), {recursive: true, force: true});
        setAssetVersions(buildDocsAssets());
        const assets = new Set();
        await buildDocs(assets, await readShelf());
        for (const path of assets) copy(at(...path.split('/')), out('assets', ...path.split('/')));
        console.log('dist-site/docs written (the rest of dist-site/ is untouched)');
    }
    else { console.error(`unknown step ${step}`); process.exit(2); }
}
export {escapeHtml};
