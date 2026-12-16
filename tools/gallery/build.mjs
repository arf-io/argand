#!/usr/bin/env node
// Build the Gallery and Workshop.
//
//   node tools/gallery/build.mjs [wasm] [native] [pages]     (default: wasm pages)
//
// wasm    the SDK for wasm32-wasi (build-gallery/sdk, installed to
//         build-gallery/install-wasi) and gallery/wasm on it, giving
//         build-gallery/wasm/argand.wasm
// native  the SDK for this machine (build, installed to install), on that
//         install the scene-json runners (build-scene) and the catalog
//         runner (build-catalog), which the tests compare against, and the
//         terminal Gallery (build-terminal/argand-gallery)
// pages   dist/Argand-Gallery.html and dist/Argand-Workshop.html: one
//         file each, with the module, scripts, styles and catalogue embedded
import {execFileSync} from 'node:child_process';
import {existsSync, mkdirSync, readFileSync, writeFileSync} from 'node:fs';
import {dirname, join, relative, resolve} from 'node:path';
import {fileURLToPath} from 'node:url';
import {bundle} from './bundle.mjs';

const repo = resolve(dirname(fileURLToPath(import.meta.url)), '..', '..');
const at = (...p) => join(repo, ...p);
const run = (cmd, args) => {
    console.log(`$ ${cmd} ${args.map(a => a.startsWith(repo) ? relative(repo, a) || '.' : a).join(' ')}`);
    execFileSync(cmd, args, {stdio: 'inherit', cwd: repo});
};
// ARGAND_JOBS caps the parallel build jobs (a loaded machine); else one per core.
const jobs = process.env.ARGAND_JOBS ?? String(Math.max(2, (await import('node:os')).availableParallelism?.() ?? 4));

export function buildWasm() {
    const toolchain = at('tools', 'wasi', 'toolchain.cmake');
    run('cmake', ['-S', repo, '-B', at('build-gallery', 'sdk'), `-DCMAKE_TOOLCHAIN_FILE=${toolchain}`,
                  '-DCMAKE_BUILD_TYPE=Release', '-DBUILD_TESTING=OFF', '-DARGAND_BUILD_EXAMPLES=OFF', '-DCMAKE_C_FLAGS=']);
    run('cmake', ['--build', at('build-gallery', 'sdk'), '-j', jobs]);
    run('cmake', ['--install', at('build-gallery', 'sdk'), '--prefix', at('build-gallery', 'install-wasi')]);
    run('cmake', ['-S', at('gallery', 'wasm'), '-B', at('build-gallery', 'wasm'), `-DCMAKE_TOOLCHAIN_FILE=${toolchain}`,
                  `-DCMAKE_PREFIX_PATH=${at('build-gallery', 'install-wasi')}`, '-DCMAKE_BUILD_TYPE=Release']);
    run('cmake', ['--build', at('build-gallery', 'wasm'), '-j', jobs]);
}

export function buildNative() {
    run('cmake', ['-S', repo, '-B', at('build')]);
    run('cmake', ['--build', at('build'), '-j', jobs]);
    run('cmake', ['--install', at('build'), '--prefix', at('install')]);
    run('cmake', ['-S', at('examples', 'scene-json'), '-B', at('build-scene'), `-DCMAKE_PREFIX_PATH=${at('install')}`]);
    run('cmake', ['--build', at('build-scene'), '-j', jobs]);
    for (const [source, binary] of [['catalog', 'build-catalog'], [join('gallery', 'native'), 'build-terminal']]) {
        run('cmake', ['-S', at(source), '-B', at(binary), `-DCMAKE_PREFIX_PATH=${at('install')}`]);
        run('cmake', ['--build', at(binary), '-j', jobs]);
    }
}

// The catalogue with every document inlined, so the page needs no files.
export function catalogueData() {
    const catalogue = JSON.parse(readFileSync(at('gallery', 'catalogue.json'), 'utf8'));
    for (const entry of catalogue.entries) {
        if (entry.document && !entry.steps) {
            const doc = JSON.parse(readFileSync(at(entry.document), 'utf8'));
            entry.source = entry.document;
            entry.document = doc;
        }
    }
    return catalogue;
}

export function buildPages(only = []) {
    const wasm = at('build-gallery', 'wasm', 'argand.wasm');
    if (!existsSync(wasm)) throw new Error('no module: run `node tools/gallery/build.mjs wasm` first');
    mkdirSync(at('dist'), {recursive: true});
    const data = {
        wasm: readFileSync(wasm).toString('base64'),
        catalogue: catalogueData(),
        sources: {'argand.mjs': readFileSync(at('gallery', 'web', 'argand.mjs'), 'utf8')},
    };
    for (const [page, entry, title] of [['Argand-Gallery.html', 'gallery-app.mjs', 'Argand Gallery'],
                                         ['Argand-Workshop.html', 'workshop-app.mjs', 'Argand Workshop']]) {
        if (only.length && !only.includes(page)) continue;
        const script = bundle(at('gallery', 'web'), entry);
        const css = readFileSync(at('gallery', 'web', 'style.css'), 'utf8');
        const html = readFileSync(at('gallery', 'web', 'page.html'), 'utf8')
            .replace('{{title}}', title)
            .replace('{{style}}', () => css)
            .replace('{{data}}', () => JSON.stringify(data).replace(/</g, '\\u003c'))
            .replace('{{script}}', () => script.replace(/<\/script/gi, '<\\/script'));
        writeFileSync(at('dist', page), html);
        console.log(`${relative(repo, at('dist', page))}: ${(html.length / 1024 / 1024).toFixed(2)} MiB`);
    }
}

if (import.meta.url === `file://${process.argv[1]}`) {
    const steps = process.argv.slice(2);
    const want = steps.length ? steps : ['wasm', 'pages'];
    for (const step of want) {
        if (step === 'wasm') buildWasm();
        else if (step === 'native') buildNative();
        else if (step === 'pages') buildPages();
        else if (step.endsWith('.html')) buildPages([step]);
        else { console.error(`unknown step ${step}`); process.exit(2); }
    }
}
