// The site's pages: what each says, and the shell they share.
import {readFileSync} from 'node:fs';
import {PALETTE, commandsOf, settings, slugOf} from './components.mjs';
import {LANGUAGES} from './src/js/program.mjs';
import {highlight} from './src/js/highlight.mjs';
import {SIZES} from './src/js/letters.mjs';

const SOURCE = 'https://github.com/arf-io/argand';
// The SDK's version where it is set, so every page names the release it was built from.
const VERSION = /^project\(Argand VERSION (\d+\.\d+\.\d+)/m.exec(readFileSync(new URL('../CMakeLists.txt', import.meta.url), 'utf8'))[1];
// Where the site is served. Pages name it in their canonical links, and the page for a missing address links back to its root.
export const ADDRESS = 'https://argand.dev/';
const ROOT = new URL(ADDRESS).pathname;
const e = s => String(s).replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;');

// The documentation: every page is a Markdown file in the repository,
// rendered as it is. To add one, name it here.
// The components of packs/components.json have a page each, made from what the SDK says of them (site/components.mjs).
const SHELF = JSON.parse(readFileSync(new URL('../packs/components.json', import.meta.url), 'utf8')).components
    .map(({name, group, what}) => ({slug: slugOf(name), title: name, line: what, component: true, part: group}));
export const DOCS = [
    {name: 'Start', pages: [
        {slug: 'overview', source: 'README.md', title: 'Overview', line: 'What is in the library, how to build it, and a useful program that fits on one page.'},
        {slug: 'quickstart', source: 'docs/QUICKSTART.md', title: 'Quickstart', line: 'Build Field Log, a small program for keeping notes, then open it up and see how it works.'},
        {slug: 'install', source: 'docs/COMPATIBILITY.md', title: 'Install and compatibility', line: 'Install the SDK, choose the parts you want, check your platform, and mend a setup that fails.'},
        {slug: 'releases', source: 'docs/RELEASES.md', title: 'Release builds', line: 'What is in a release archive, and how to build one yourself.'},
    ]},
    {name: 'Components', pages: [
        {slug: 'components', title: 'All components', line: 'Every component, running, beside the code that draws it. Bring some time.', all: true},
        {slug: 'run', source: 'docs/RUN-A-SCREEN.md', title: 'Run the code', line: 'Take the code from a component\'s page and run it in your terminal, as JSON, C, Rust, Go, Python or TypeScript.'},
        ...SHELF,
    ]},
    {name: 'Build', pages: [
        {slug: 'modules', source: 'docs/COMPONENTS.md', title: 'Module catalog', line: 'The whole cupboard in one table, with the header of every piece and a program that uses it.'},
        {slug: 'custom-component', source: 'docs/CUSTOM-COMPONENT.md', title: 'A custom component', line: 'Make a part that nobody has made yet, starting from a small pulse with a timer.'},
        {slug: 'scene', source: 'docs/SCENE.md', title: 'Scene documents', line: 'Build a whole screen by sending it JSON commands, then bring it to life by sending more.'},
        {slug: 'packs', source: 'docs/PACKS.md', title: 'Component packs', line: 'Finished gauges, prompts and titles to place by name, and how to write packs of your own.'},
        {slug: 'controls', source: 'docs/CONTROL-REFERENCE.md', title: 'Control reference', line: 'Buttons, choices, editors and the rest of the parts that answer back, with their keys.'},
        {slug: 'text-recipes', source: 'docs/TEXT-RECIPES.md', title: 'Text effect recipes', line: 'Ways for a line of text to arrive, from a fade for each letter to the 52 named transitions.'},
        {slug: 'panel-recipes', source: 'docs/PANEL-RECIPES.md', title: 'Panel transition recipes', line: 'Slide a panel in, open it like an aperture, or take it apart and let the pieces go their own way.'},
    ]},
    {name: 'Languages', pages: [
        {slug: 'bindings', source: 'docs/BINDINGS.md', title: 'Language bindings', line: 'Use Argand in the language you enjoy. What each binding covers, and how to install it.'},
        {slug: 'go', source: 'bindings/go/README.md', title: 'Go', line: 'Charts, windows and weather from Go, through cgo.'},
        {slug: 'rust', source: 'bindings/rust/README.md', title: 'Rust', line: 'Owned types for the common things, and every function of the C headers in a raw module.'},
        {slug: 'typescript', source: 'bindings/typescript/README.md', title: 'TypeScript', line: 'One package for Node and the browser, with the library inside it as WebAssembly.'},
        {slug: 'python', source: 'bindings/python/README.md', title: 'Python', line: 'Build a wheel that carries the C library, import it, and start trying things out.'},
    ]},
    {name: 'Applications', pages: [
        {slug: 'exhibits', source: 'apps/exhibits/README.md', title: 'Writing an exhibit', line: 'Hang a screen of your own in the Gallery, from one JSON document and the code that feeds it.'},
        {slug: 'catalogue', source: 'gallery/README.md', title: 'Catalogue and Workshop', line: 'Two web pages that hold every component and effect, each in a single file that works offline.'},
        {slug: 'workshop-projects', source: 'gallery/PROJECT.md', title: 'Workshop projects', line: 'The JSON file that the Workshop saves, loads and exports from.'},
        {slug: 'catalog-vocabulary', source: 'catalog/README.md', title: 'Catalog command vocabulary', line: 'The short commands that the catalogue\'s screens are written in, and how they run over a scene.'},
        {slug: 'player-go', source: 'apps/players/go/README.md', title: 'Go player', line: 'Play a Gallery exhibit from Go, and find its cells the same as the C player\'s.'},
        {slug: 'player-rust', source: 'apps/players/rust/README.md', title: 'Rust player', line: 'Play a Gallery exhibit from Rust, and find its cells the same as the C player\'s.'},
        {slug: 'player-python', source: 'apps/players/python/README.md', title: 'Python player', line: 'Play a Gallery exhibit from Python, and find its cells the same as the C player\'s.'},
    ]},
    {name: 'Examples', pages: [
        {slug: 'example-widget-sheet', source: 'examples/widget-sheet/README.md', title: 'Widget sheet', line: 'A fitting room for nineteen kinds of widget, with the options that change how they look.'},
        {slug: 'example-stage-sheet', source: 'examples/stage-sheet/README.md', title: 'Stage sheet', line: 'Write a screen like a shopping list, one part to a line, and draw it at any moment.'},
        {slug: 'example-mixed-materials', source: 'examples/mixed-materials/README.md', title: 'Mixed materials', line: 'One donut baked three times, in whole cells, half blocks and braille, over moving waves.'},
        {slug: 'example-scenic-art', source: 'examples/scenic-art/README.md', title: 'Scenic art', line: 'Five landscapes to look out on, made of triangles, lines and points and drawn in braille.'},
        {slug: 'example-model-view', source: 'examples/model-view/README.md', title: 'Model view', line: 'Bring an OBJ file and have it in your terminal, lit, in three calls.'},
        {slug: 'example-model-bench', source: 'examples/model-bench/README.md', title: 'Model bench', line: 'A workbench for a textured 3D mesh that you turn and click while you type notes beside it.'},
        {slug: 'example-camera-sky', source: 'examples/camera-sky/README.md', title: 'Camera and sky', line: 'Fly a camera through seven skies, by hand or by flight plan. Barrel rolls are encouraged.'},
        {slug: 'example-graph-3d', source: 'examples/graph-3d/README.md', title: 'Graph in space', line: 'A plan of work that hangs among the stars, with an inspector for the card you select.'},
        {slug: 'example-surface-flow-float', source: 'examples/surface-flow-float/README.md', title: 'Surface, flow and float', line: 'A float on waves, a waterfall, rain on leaves and a channel that fills a pool.'},
        {slug: 'example-surface-lab', source: 'examples/surface-lab/README.md', title: 'Surface lab', line: 'One float on one small patch of waves, with all the numbers behind each step.'},
        {slug: 'example-scene-gallery', source: 'examples/scene-gallery/README.md', title: 'Scene gallery', line: 'Flight Deck, Tidal Console, Orbital Review and Signal Desk, four screens to pull apart.'},
    ]},
    {name: 'By area', pages: [
        {slug: 'areas', source: 'docs/areas/README.md', title: 'Reference by area', line: 'One page for each part of the library, with its headers, options, example and tests.'},
        {slug: 'text-transitions', source: 'docs/areas/text-transitions.md', title: 'Text transitions', line: 'Text that rains down, clatters like a station board or weaves itself together, in 52 named ways.'},
        {slug: 'windows', source: 'docs/areas/windows.md', title: 'Windows', line: 'Windows that float, dock and stack, and 43 ways to open and close them, origami among them.'},
        {slug: 'widgets-and-prompts', source: 'docs/areas/widgets-and-prompts.md', title: 'Widgets and prompts', line: 'The stock widgets and prompts, and the skins, carets and typing effects to dress them in.'},
        {slug: 'tables', source: 'docs/areas/tables.md', title: 'Tables', line: 'Headings that stay and sort, numbers that line up, and a hundred thousand rows without the wait.'},
        {slug: 'lanes', source: 'docs/areas/lanes.md', title: 'Lanes over time', line: 'Who did what and when, a line for each, with marks to point at and a wheel to zoom with.'},
        {slug: 'differences', source: 'docs/areas/differences.md', title: 'Differences', line: 'What became of a text, down to the word, with the quiet parts folded away until you ask.'},
        {slug: 'terminals', source: 'docs/areas/terminal.md', title: 'A terminal', line: 'The screen of a program inside yours: its bytes go in, and every key you press comes out.'},
        {slug: 'forms', source: 'docs/areas/forms.md', title: 'Forms', line: 'Fields with their rules, each error under its field, and nothing sent until all of it holds up.'},
        {slug: 'code-and-markdown', source: 'docs/areas/markdown.md', title: 'Code and Markdown', line: 'Programs in color, and Markdown that is laid out while it is still arriving, letter by letter if need be.'},
        {slug: 'keyboard', source: 'docs/areas/keyboard.md', title: 'Tab goes everywhere', line: 'Everything a click can reach, without a mouse, in a terminal, a browser and a window.'},
        {slug: 'keys', source: 'docs/areas/keys.md', title: 'Keys that are down', line: 'Hold two keys and walk in a curve, on any keyboard layout, and stand still when you let go.'},
        {slug: 'fingers', source: 'docs/areas/fingers.md', title: 'Fingers and gestures', line: 'Pull a map wider with two fingers, turn it and push it about, or move two sliders at once.'},
        {slug: 'links-and-copy', source: 'docs/areas/links-and-copy.md', title: 'Links and copying', line: 'Words that open a page, and the copy keys everybody knows, in a terminal, a browser and a window.'},
        {slug: 'reading', source: 'docs/areas/reading.md', title: 'What the screen says', line: 'The whole screen in words, from top to bottom, for ears, for tests and for anybody who asks.'},
        {slug: 'letters', source: 'docs/areas/letters.md', title: 'Bold, italic, underlined, struck', line: 'Four marks that a letter can have, and what a terminal, a browser and a window make of them.'},
        {slug: 'gradients', source: 'docs/areas/gradients.md', title: 'Gradients', line: 'Colours that run into one another, behind your words, on their letters or inside each cell, in a terminal of any age.'},
        {slug: 'pictures', source: 'docs/areas/pictures.md', title: 'Pictures', line: 'Photographs, GIFs that play and pixel art, in real pixels where the terminal has them and in characters everywhere.'},
        {slug: 'plots', source: 'docs/areas/plots.md', title: 'Plots', line: 'Bars, pies, donuts, lines, scatter plots and very large digits, smoother than you would expect.'},
        {slug: 'graphs', source: 'docs/areas/graphs.md', title: 'Graphs', line: 'Bring the nodes and the edges, and have them laid out in layers, in rings or by force, flat or in 3D.'},
        {slug: 'spatial', source: 'docs/areas/spatial.md', title: 'Spatial and 3D', line: 'Cameras, meshes, projection and picking, and the rasterizer that turns 3D into characters.'},
        {slug: 'camera', source: 'docs/areas/camera.md', title: 'Camera and backdrops', line: 'Fly through a starfield by hand or by flight plan, with seven skies and two starfields to choose from.'},
        {slug: 'stage', source: 'docs/areas/stage.md', title: 'Stage components', line: 'Screens drawn like a poster, with every piece at an exact place over a slowly moving pattern.'},
        {slug: 'weather-and-particles', source: 'docs/areas/weather.md', title: 'Weather and particles', line: 'Ask for rain, embers or a snow globe by name. There are 28 weathers, and the parts to make more.'},
        {slug: 'simulation', source: 'docs/areas/simulation.md', title: 'Simulation', line: 'Waves, channel flow, spray, foam, heat and things that float, stepped by your program.'},
        {slug: 'simulation-view', source: 'docs/areas/simulation-view.md', title: 'Simulation view', line: 'A waterfall, its pool and a float that bobs on it, as one component that can be saved while it runs.'},
        {slug: 'assets', source: 'docs/areas/assets.md', title: 'Assets', line: 'TheDraw and TrueType lettering, ANSI art, named palettes and 24 materials to paint with.'},
        {slug: 'scenes', source: 'docs/areas/scenes.md', title: 'Declarative scenes', line: 'JSON commands, values, expressions, triggers and snapshots, with the headers behind them.'},
        {slug: 'watch-and-test', source: 'docs/areas/scene-tests.md', title: 'Watch and test a screen', line: 'Save the file and see it at once, with what you typed still there. Then let a test press the buttons.'},
        {slug: 'integer-core', source: 'docs/areas/integer.md', title: 'The integer core', line: 'The haze, the stars and 36 text transitions without floating point, for a kernel console or a boot menu.'},
        {slug: 'web-host', source: 'docs/areas/web-host.md', title: 'Web host', line: 'Serve a screen to the browsers on your computer, by itself or beside the terminal it runs in.'},
        {slug: 'gtk-host', source: 'docs/areas/gtk-host.md', title: 'GTK host', line: 'The same screen in a GTK 4 window, with its keys, pointer, wheel and resizing.'},
        {slug: 'egui', source: 'docs/areas/egui.md', title: 'egui', line: 'A sunset in letters, as a widget in your egui program.'},
        {slug: 'swift', source: 'docs/areas/swift.md', title: 'Swift', line: 'A storm in letters, as a view in your Mac program.'},
        {slug: 'window-harness', source: 'docs/areas/window-harness.md', title: 'Window harness', line: 'One program in a terminal, in a window, in both at once, in browsers or nowhere at all.'},
        {slug: 'catalogue-screens', source: 'docs/areas/catalogue-screens.md', title: 'Catalogue screens', line: 'The flat command language of the catalogue, and the screens that are written in it.'},
    ]},
    {name: 'Contribute', pages: [
        {slug: 'contributing', source: 'CONTRIBUTING.md', title: 'Contributing', line: 'Come and join in. What a pull request needs before it can be merged.'},
        {slug: 'llms', source: 'LLMs.md', title: 'For language models', line: 'The whole SDK on one page, for a model that has been asked to make something with it.'},
        {slug: 'agents', source: 'AGENTS.md', title: 'For agents', line: 'How an agent builds, tests and reports when it changes this repository.'},
        {slug: 'claude', source: 'CLAUDE.md', title: 'For Claude', line: 'A few things more for Claude, on top of the instructions for agents.'},
        {slug: 'gemini', source: 'GEMINI.md', title: 'For Gemini', line: 'A few things more for Gemini, on top of the instructions for agents.'},
        {slug: 'license', source: 'LICENSE.md', title: 'Licence', line: 'Apache License 2.0, in full.'},
    ]},
    {name: 'Underneath', pages: [
        {slug: 'contracts', source: 'docs/CONTRACTS.md', title: 'Public contracts', line: 'What each function promises about ownership, time and errors.'},
        {slug: 'component-protocol', source: 'docs/COMPONENT-PROTOCOL.md', title: 'Component and host contracts', line: 'The order of events between a component, the tree and its host, and what happens on failure.'},
        {slug: 'abi', source: 'docs/ABI.md', title: 'C ABI', line: 'For the author of a binding: version checks, ownership and the lifetime of callbacks.'},
        {slug: 'abi-changes', source: 'docs/ABI-3-CHANGES.md', title: 'Changes since the first release', line: 'Every identifier of the C interface that changed since Argand\'s first release, and what takes its place.'},
        {slug: 'packages', source: 'docs/PACKAGE-DEPENDENCIES.md', title: 'Package dependencies', line: 'Which part of the SDK uses which, and the CMake target each one is in.'},
        {slug: 'windows-host', source: 'docs/WINDOWS-HOST.md', title: 'Windows console host', line: 'Run a C program in a Windows console that it owns.'},
        {slug: 'over-ssh', source: 'docs/OVER-SSH.md', title: 'Over SSH', line: 'Run a program on another machine and see it in the terminal you sit at: colours, characters, tmux and slow connections.'},
        {slug: 'binding-replay', source: 'tests/consumer/binding_replay/README.md', title: 'Binding replay test', line: 'One component tree, replayed in five languages, with every cell compared.'},
        {slug: 'windows-console-test', source: 'tests/consumer/windows_attached_console/README.md', title: 'Windows console test', line: 'A check, run by hand, that a live Windows console takes input and is restored afterwards.'},
        {slug: 'site', source: 'site/README.md', title: 'This site', line: 'How the website and its WebAssembly programs are built, tested and published.'},
    ]},
];

const ICON = "data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 32 32'%3E%3Crect width='32' height='32' fill='%23120a13'/%3E%3Cpath d='M7 25L16 7l9 18M10.5 18.5h11' fill='none' stroke='%23ff8b3d' stroke-width='2.6' stroke-dasharray='1.2 2.2' stroke-linecap='round'/%3E%3C/svg%3E";

// The build names the script and the stylesheet by a hash of their content
// (see site/build.mjs), so a page never loads ones kept from an earlier build.
let ASSET = {script: '', css: '', docsCss: '', docsScript: '', live: '', theme: '', ahead: {}};
export function setAssetVersions({script = '', css = '', docsCss = '', docsScript = '', live = '', theme = '', ahead = {}} = {}) {
    const q = v => (v ? `?v=${v}` : '');
    ASSET = {script: q(script), css: q(css), docsCss: q(docsCss), docsScript: q(docsScript), live: q(live), theme: q(theme),
             ahead: Object.fromEntries(Object.entries(ahead).map(([file, version]) => [file, q(version)]))};
}

// connect names the hosts a page may reach besides the site itself: none, except where a page asks.
// docs: the documentation's extra stylesheet, the theme script that runs before the first paint
// (a file, not inline: the policy has no inline script) and the docs script.
function shell({title, description, root, path, body, bodyClass = '', script = true, connect = '', docs = false, live = false, ahead = false, refresh = ''}) {
    return `<!doctype html>
<html lang="en"${docs ? ` class="dx" data-root="${root}"` : ''}>
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">${refresh ? `\n<meta http-equiv="refresh" content="0; url=${refresh}">` : ''}
<meta http-equiv="Content-Security-Policy" content="default-src 'self'; script-src 'self' 'wasm-unsafe-eval'; style-src 'self'; img-src 'self' data: blob:; connect-src 'self'${connect ? ` ${connect}` : ''}; base-uri 'self'; form-action 'none'">
${docs ? `<meta name="color-scheme" content="dark light">
<meta name="theme-color" content="#120a13" media="(prefers-color-scheme: dark)">
<meta name="theme-color" content="#fcfcfe" media="(prefers-color-scheme: light)">
<script src="${root}js/theme.js${ASSET.theme}"></script>` : `<meta name="color-scheme" content="dark">
<meta name="theme-color" content="#120a13">`}
<title>${e(title)}</title>
<meta name="description" content="${e(description)}">
<meta property="og:type" content="website">
<meta property="og:site_name" content="Argand">
<meta property="og:title" content="${e(title)}">
<meta property="og:description" content="${e(description)}">
<meta property="og:url" content="${ADDRESS}${path}">
<link rel="canonical" href="${ADDRESS}${path}">
<link rel="icon" href="${ICON}">
<link rel="stylesheet" href="${root}site.css${ASSET.css}">
${ahead ? Object.entries(ASSET.ahead).map(([file, version]) => (file.endsWith('.wasm')
        ? `<link rel="preload" as="fetch" type="application/wasm" crossorigin href="${root}${file}${version}">`
        : `<link rel="modulepreload" href="${root}${file}${version}">`) + '\n').join('') : ''}${docs ? `<link rel="stylesheet" href="${root}docs.css${ASSET.docsCss}">
` : ''}</head>
<body${bodyClass ? ` class="${bodyClass}"` : ''}>
<a class="skip" href="#content">Skip to the content</a>
${body}
${script ? `<script type="module" src="${root}js/site.mjs${ASSET.script}"></script>` : ''}
${docs ? `<script type="module" src="${root}js/docs.mjs${ASSET.docsScript}"></script>
` : ''}${live ? `<script type="module" src="${root}js/live.mjs${ASSET.live}"></script>
` : ''}</body>
</html>
`;
}

const NAV = [['gallery/', 'Gallery'], ['stage/', 'Stage'], ['docs/', 'Docs'], ['catalogue/', 'Catalogue'], ['workshop/', 'Workshop']];
function topbar(root, where, current, {lead = '', extra = ''} = {}) {
    return `<header class="topbar"><div class="inner">
${lead}<a class="mark" href="${root}">ARGAND</a><span class="where">${e(where)}</span>
<nav aria-label="Site">${NAV.map(([href, name]) => `<a href="${root}${href}"${href === current ? ' aria-current="page"' : ''}>${name}</a>`).join('')}<a href="${SOURCE}">Source</a></nav>${extra}
</div></header>`;
}

// Whose it is: the first year, and the year the site is built in when that is a later one.
const whose = (year = new Date().getUTCFullYear()) => `&copy; 2026${year > 2026 ? `&ndash;${year}` : ''} Damien Heiser and <a href="https://arf.io">Augment Research Foundry</a> (arf.io), with contributions by D.L.V.`;

// The front page draws its own (apps/front, STOP_FOOT). This one is there for who has it read aloud, comes to it with the
// keyboard, or has no JavaScript (site.css, .told), and its places are in the part of the page that says what is drawn.
function footer(root, places = true) {
    return `<footer class="site">
<p class="built">Argand is built with Argand</p>
<p><a href="${SOURCE}/releases/tag/Argand-v${VERSION}">Argand SDK ${VERSION}</a> &middot; Apache License 2.0 &middot; ${whose()} &middot; Headings in <a href="${root}licences/alfa-slab-one.txt">Alfa Slab One</a></p>${places ? `
<nav aria-label="Footer"><a href="${root}gallery/">Gallery</a><a href="${root}stage/">Argand Stage</a><a href="${root}docs/">Docs</a><a href="${root}catalogue/">Catalogue</a><a href="${root}workshop/">Workshop</a><a href="${SOURCE}">Source</a></nav>` : ''}
</footer>`;
}

const stage = (app, attrs, label, poster) =>
    `<div class="stage ${attrs.includes('data-keys="none"') ? '' : 'interactive'}" data-app="${app}" ${attrs}><canvas tabindex="${attrs.includes('data-keys="none"') ? -1 : 0}" role="img" aria-label="${e(label)}"></canvas><p class="poster">${e(poster)}</p></div>`;

// ---- the front page ------------------------------------------------------

// The page is one program (apps/front), which is scrolled through, and it draws everything there is to see. What it says
// stands here as text too, for who reads the page aloud, searches it, or has no JavaScript: the same words, from the same
// file (apps/front/story.h).
export function storyOf(source) {
    const unquoted = text => text.replace(/\\n/g, ' ').replace(/\\(.)/g, '$1');
    const table = source.slice(source.indexOf('static const Stop stops[]'), source.indexOf('enum { STOPS'));
    const stops = [...table.matchAll(/\{(NULL|"[a-z]+"), "((?:[^"\\]|\\.)*)", "((?:[^"\\]|\\.)*)",\s*(STOP_[A-Z]+), (NULL|"[a-z/-]+")/g)]
        .map(([, chapter, heading, text, kind, piece]) => ({chapter: chapter === 'NULL' ? null : chapter.slice(1, -1), heading: unquoted(heading), text: unquoted(text),
                                                           kind, piece: piece === 'NULL' ? null : piece.slice(1, -1)}));
    const list = name => source.slice(source.indexOf(name), source.indexOf('};', source.indexOf(name)));
    const build = [...list('build_lines[]').matchAll(/^ {4}"((?:[^"\\]|\\.)*)",$/gm)].map(m => unquoted(m[1]));
    const ways = [...list('ways[]').matchAll(/\{(FROM_[A-Z]+), "([^"]+)", "([^"]+)", "([^"]+)"\}/g)].map(([, from, label, url, line]) => ({from, label, url, line}));
    // Under the words: the lines that make what a stop shows, and more about it.
    const samples = source.slice(source.indexOf('static const Sample samples[]'), source.indexOf('\n};', source.indexOf('static const Sample samples[]')));
    for (const [, of, made, lines, title, text] of samples.matchAll(/\{"((?:[^"\\]|\\.)*)", (NULL|"[A-Za-z]+"),\s*\{(NULL|"(?:[^"\\]|\\.)*"(?:,\s*"(?:[^"\\]|\\.)*")*)\},\s*"((?:[^"\\]|\\.)*)",\s*"((?:[^"\\]|\\.)*)"\}/g)) {
        const stop = stops.find(s => s.heading === unquoted(of));
        if (!stop) throw new Error(`apps/front/story.h has a sample for ${of}, which is no stop`);
        stop.sample = {made: made === 'NULL' ? null : made.slice(1, -1), lines: [...lines.matchAll(/"((?:[^"\\]|\\.)*)"/g)].map(m => m[1].replace(/\\(.)/g, '$1')), title: unquoted(title), text: unquoted(text)};
    }
    return {stops, build, ways};
}

export function home({story, feeds}) {
    const said = text => text.charAt(0) + text.slice(1).toLowerCase();
    const under = s => !s ? '' : `${s.made ? `\n<pre aria-label="${s.made}"><code>${e(s.lines.join('\n'))}</code></pre>` : ''}\n<p>${e(s.title)}: ${e(s.text)}</p>`;
    const part = (stop, i) => {
        const level = stop.chapter ? 2 : 3, open = stop.chapter ? `${i > 1 ? '</section>\n' : ''}<section id="${stop.chapter}" aria-labelledby="${stop.chapter}-h">\n` : '';
        let more = '';
        const doors = (...from) => `\n<ul>${story.ways.filter(w => from.includes(w.from)).map(w => `<li><a href="${w.url}">${e(w.label)}</a>: ${e(w.line)}</li>`).join('')}</ul>`;
        if (stop.piece === 'studio') more = '\n<p class="alone"><a href="stage/">Open Argand Stage</a></p>';
        else if (stop.piece?.startsWith('parts/') && stop.kind === 'STOP_SCREEN') more = '\n<p class="alone"><a href="docs/components/">All components, running, with their code</a></p>';
        else if (stop.kind === 'STOP_SCREEN' && stop.piece !== 'front') more = `\n<p class="alone"><a href="gallery/#${stop.piece}">${e(said(stop.heading))} in the Gallery</a></p>`;
        if (stop.kind === 'STOP_CODE') more = `\n${feeds.map(f => `<div role="tabpanel" id="feed-${f.ext}" aria-label="${f.name}"><h3>${f.name}</h3><pre><code>${f.html}</code></pre></div>`).join('\n')}\n<p class="alone"><a href="docs/bindings/">Compare the bindings</a></p>`;
        if (stop.kind === 'STOP_BUILD') more = `\n<pre><code>${story.build.map(e).join('\n')}</code></pre>`;
        if (stop.kind === 'STOP_WHERE') more = doors('FROM_WHERE');
        if (stop.kind === 'STOP_PEOPLE') more = doors('FROM_PEOPLE');
        if (stop.kind === 'STOP_AGENTS') more = doors('FROM_SKILLS', 'FROM_GUIDES');
        if (stop.kind === 'STOP_END') more = doors('FROM_END');
        if (stop.kind === 'STOP_FOOT') more = doors('FROM_SITE', 'FROM_BOOKS', 'FROM_SOURCE');
        return `${open}<h${level}${stop.chapter ? ` id="${stop.chapter}-h"` : ''}>${e(said(stop.heading))}</h${level}>\n<p>${e(stop.text)}</p>${under(stop.sample)}${more}`;
    };
    const [top, ...rest] = story.stops;
    const body = `<div class="story">
${stage('front', '', 'A terminal program that moves as you scroll: the word Argand over a desert at night, then the places it runs in, drawing methods, running programs, the components, Argand Stage, code, a recorded build, and where to go next. The text that follows says the same. Up and Down move between stops, V changes the characters it is drawn with, Enter gives the keys to the program on screen and Escape takes them back.', 'A R G A N D')}
</div>
<main id="content" class="said">
<h1>Argand</h1>
<p>${e(top.text)}</p>
<nav aria-label="Main"><a href="gallery/">Gallery</a> <a href="stage/">Argand Stage</a> <a href="docs/">Documentation</a> <a href="${SOURCE}">Source on GitHub</a></nav>
${rest.map((stop, i) => part(stop, i + 1)).join('\n')}
</section>
</main>
${footer('', false)}`;
    return shell({title: 'Argand: a playful terminal, with charts, 3D, weather and shaders in characters',
                  description: 'Fold windows like origami, let it snow behind a progress bar, fly a camera through the stars, all in terminal characters. A C library with bindings for Rust, Go, Python and TypeScript.',
                  root: '', path: '', body, ahead: true});
}

// ---- a full-window application -------------------------------------------

const APPS = {
    gallery: {
        title: 'Argand Gallery', where: 'Gallery',
        description: 'A hall of fifteen terminal programs to walk through and play with, from a station board for imaginary towns to a radio that writes its own tunes. Made with Argand, running in your browser.',
        label: 'The Argand Gallery. The arrow keys walk between exhibits, Enter opens one and Escape returns to the hall. Tab goes to everything that can be clicked. F4 changes its characters and colours, C shows its code and Q leaves.',
        attrs: 'data-keys="page" data-wheel="always" data-hash-exhibit data-quit="./" data-letters="letters" data-min-columns="72" data-min-rows="34"',
        poster: 'Loading the Gallery',
        notes: ({exhibits}) => `<p>The Gallery is a hall of ${exhibits.length} programs to play with, and the hall is a terminal program itself. Here you will find ${exhibits.join(', ')}. Walk between them with the arrow keys, press Enter to step into one and Escape to return to the hall. C shows the code behind an exhibit, so you can see how it was done, and Q goes back to the front page. F4 changes the characters an exhibit is drawn with and its colours, from a stock palette or one you mix yourself. Your browser keeps the choice.</p>`,
    },
    studio: {
        title: 'Argand Stage', where: 'Argand Stage',
        description: 'Build a terminal screen in the browser: place the parts, animate them on a timeline and export a program in C, Rust, Go, Python or TypeScript.',
        label: 'The Argand Stage, with a shelf of parts, a stage to place them on, a panel of their settings and a timeline. Tab goes to everything that can be clicked. Press the question mark for help.',
        attrs: 'data-keys="page" data-wheel="always" data-tray="tray" data-models="model-file" data-letters="letters" data-min-columns="72" data-min-rows="24"',
        poster: 'Loading Argand Stage',
        notes: () => '<p>Argand Stage is a terminal program for building terminal screens. Click a part on the shelf to place it in the middle of the stage. Open <strong>samples</strong> to start from one of six complete screens.</p>'
            + '<p>Save keeps a screen in this browser&rsquo;s library. Export downloads one zip file with the scene document and a program in each of C, Rust, Go, Python and TypeScript. Saved screens can be downloaded from the bottom right of the window.</p>'
            + '<p>To bring in a file, choose <strong>open a file</strong> at the bottom right or drop it on Argand Stage. Your files stay in your browser.</p>'
            + '<ul><li>A Wavefront OBJ file (up to 6 MiB) becomes a Model on the screen. The browser keeps it across reloads, and a saved screen carries it.</li>'
            + '<li>A PNG, JPEG or GIF file (up to 6 MiB) becomes a Picture, and a GIF plays. A saved screen carries it.</li>'
            + '<li>A program in C, Rust, Go, Python or TypeScript (up to 16 MiB) is read and never run. Argand Stage opens the scene commands it finds, and the import sheet (press I) lists each line it could not read. A program that Argand Stage exported opens as its original project.</li>'
            + '<li>A screen saved as a .json file opens as a project.</li>'
            + '<li>A TheDraw font (.tdf) becomes a font of the screen. If a setting that asks for a file is selected, the file goes there.</li></ul>',
    },
};

export function appPage(name, data) {
    const app = APPS[name];
    const body = `<main id="content">
${stage(name, app.attrs, app.label, app.poster)}
<div class="sr-only"><h1>${app.title}</h1>${app.notes(data)}<p><a href="../">Back to Argand</a></p></div>
</main>
<p class="letters-hint" id="letters-hint" role="status" hidden></p>
<div class="app-bar">
<label class="letters">letters <select id="letters" title="How large the letters are. Fitted: the whole program is in the window. Larger ones can take more than the window, which then moves over the program.">${SIZES.map(size => `<option>${size.id}</option>`).join('')}</select></label>
${name === 'studio' ? '<label class="models">open a file<input type="file" id="model-file" hidden></label>\n' : ''}<a class="way-out" href="../">&larr; argand</a>
</div>${name === 'studio' ? '\n<div class="tray" id="tray" aria-label="Files Argand Stage wrote" aria-live="polite"></div>' : ''}`;
    // Argand Stage fetches a TheDraw font a visitor picks from GitHub's raw file host; no other page reaches any host.
    return shell({title: app.title, description: app.description, root: '../', path: `${name}/`, body, bodyClass: 'app',
                  connect: name === 'studio' ? 'https://raw.githubusercontent.com' : ''});
}

// ---- documentation -------------------------------------------------------

const ICONS = {
    menu: '<path d="M3 5h14M3 10h14M3 15h14"/>',
    search: '<circle cx="9" cy="9" r="5.5"/><path d="m13.2 13.2 3.8 3.8"/>',
    sun: '<circle cx="10" cy="10" r="3.6"/><path d="M10 2.2v2M10 15.8v2M2.2 10h2M15.8 10h2M4.5 4.5l1.4 1.4M14.1 14.1l1.4 1.4M4.5 15.5l1.4-1.4M14.1 5.9l1.4-1.4"/>',
    moon: '<path d="M16.2 11.6A6.4 6.4 0 0 1 8.4 3.8a6.4 6.4 0 1 0 7.8 7.8z"/>',
    left: '<path d="M12 4 6 10l6 6"/>',
    right: '<path d="m8 4 6 6-6 6"/>',
};
const icon = name => `<svg class="ico" viewBox="0 0 20 20" width="18" height="18" aria-hidden="true" focusable="false" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round">${ICONS[name]}</svg>`;

// The controls need the docs script, so they start hidden and the script shows them.
const DOCS_LEAD = `<button type="button" class="dx-btn dx-menu" data-docs-menu aria-controls="dx-nav" aria-expanded="false" hidden>${icon('menu')}<span class="sr-only">Documentation menu</span></button>`;
const DOCS_EXTRA = `<button type="button" class="dx-btn dx-find" data-docs-search aria-haspopup="dialog" hidden>${icon('search')}<span class="dx-find-label">Search</span><kbd data-docs-key>Ctrl K</kbd></button>`
    + `<button type="button" class="dx-btn dx-theme" data-docs-theme aria-label="Switch between dark and light theme" hidden>${icon('sun')}${icon('moon')}</button>`;

const parts = group => [...Map.groupBy(group.pages.filter(page => page.component), page => page.part)];

function docsNav(root, current) {
    return `<nav class="dx-nav" id="dx-nav" aria-label="Documentation">${DOCS.map(group => `<p class="dx-group">${group.name}</p><ul>${group.pages.filter(page => !page.component).map(page =>
        `<li><a href="${root}docs/${page.slug}/"${page.slug === current ? ' aria-current="page"' : ''}>${e(page.title)}</a></li>`).join('')}</ul>${parts(group).map(([part, pages]) =>
        `<details class="dx-part"${pages.some(page => page.slug === current) ? ' open' : ''}><summary>${e(part)}</summary><ul>${pages.map(page =>
            `<li><a href="${root}docs/${page.slug}/"${page.slug === current ? ' aria-current="page"' : ''}>${e(page.title)}</a></li>`).join('')}</ul></details>`).join('')}`).join('')}<div class="dx-site"><p class="dx-group">The site</p><ul>${NAV.map(([href, name]) =>
        `<li><a href="${root}${href}">${name}</a></li>`).join('')}<li><a href="${SOURCE}">Source</a></li></ul></div></nav>`;
}

const ORDER = DOCS.flatMap(group => group.pages.map(page => ({...page, group: group.name})));

function pager(root, slug) {
    const at = ORDER.findIndex(page => page.slug === slug);
    const side = (page, rel) => (page
        ? `<a class="dx-${rel}" href="${root}docs/${page.slug}/" rel="${rel}"><span class="dx-pager-label">${rel === 'prev' ? icon('left') : ''}${rel === 'prev' ? 'Previous' : 'Next'}${rel === 'next' ? icon('right') : ''}</span><span class="dx-pager-title">${e(page.title)}</span></a>`
        : '');
    return `<nav class="dx-pager" aria-label="Previous and next pages">${side(ORDER[at - 1], 'prev')}${side(ORDER[at + 1], 'next')}</nav>`;
}

function outline(headings) {
    if (!headings || headings.length < 2) return '';
    return `<nav class="dx-toc" aria-label="On this page"><p class="dx-toc-title">On this page</p><ul>${headings.map(h =>
        `<li class="l${h.level}"><a href="#${e(h.id)}">${e(h.text)}</a></li>`).join('')}</ul></nav>`;
}

function docsPageShell({title, description, root, path, content, current, headings, home = false, live = false, tail = ''}) {
    // root: where the site's root is from this page. The docs script finds the search index from data-docs.
    const body = `${topbar(root, 'Docs', 'docs/', {lead: DOCS_LEAD, extra: DOCS_EXTRA})}
<div class="dx-layout${headings.length >= 2 ? ' has-toc' : ''}${home ? ' dx-home' : ''}" data-docs="${current ? '../' : './'}">
${docsNav(root, current)}
<main class="dx-main" id="content" tabindex="-1">
${content}
${tail}</main>
${outline(headings)}</div>
${footer(root)}`;
    return shell({title, description, root, path, body, bodyClass: 'dx-body', script: false, docs: true, live});
}

export function docPage(page, html, headings = []) {
    const root = '../../';
    const content = `<p class="dx-eyebrow">${e(ORDER.find(p => p.slug === page.slug)?.group ?? 'Docs')}</p>
<article class="prose">
${html}
</article>
<p class="dx-source"><a class="dx-edit" href="${SOURCE}/blob/main/${page.source}">${icon('right')}Edit this page</a><span>This page is <code>${e(page.source)}</code> in the repository.</span></p>
${pager(root, page.slug)}`;
    return docsPageShell({title: `${page.heading} | Argand`, description: page.line, root, path: `docs/${page.slug}/`, content, current: page.slug, headings, live: html.includes('data-live=')});
}

// ---- a component --------------------------------------------------------

const GLYPHS = {'as-drawn': 'as it was made', cell: 'whole cells', 'half-block': 'half blocks', quadrant: 'quarter blocks', sextant: 'sextants', octant: 'octants', wedge: 'wedges', braille: 'braille dots',
                finest: 'the finest the terminal has', shapes: 'the best shape for each cell', glow: 'glow', shades: 'shaded blocks', 'shapes-sextants': 'the best shape, with sextants'};
const COLORS = [['velvet', 'Velvet Circuitry'], ['tidal', 'Tidal Glass'], ['copper', 'Copper Causeway'], ['pearl', 'Pearl Cascade'], ['ember', 'Ember Hearth'], ['moss', 'Moss Lantern'],
                ['dusk', 'Dusk Orchid'], ['frost', 'Frost Signal'], ['desert', 'Desert Night']];
const canvas = label => `<canvas tabindex="0" role="img" aria-label="${e(label)}"></canvas><p class="poster">Starting&hellip;</p>`;

// Pictures in a page, running: what `said` names, parted by commas, side by side where there are more than one.
//   look SLUG or SLUG/LOOK   a component's look, which leads to its page
//   scene PATH               a scene document of the repository
//   play ID, gallery, studio a screen of the Gallery, or a whole program
export function livePictures(said, root, components, assets) {
    const all = said.split(',').map(one => livePicture(one, root, components, assets));
    return all.length > 1 ? `<div class="cx-row">${all.join('')}</div>` : all[0];
}
function livePicture(said, root, components, assets) {
    const [kind, ...args] = said.trim().split(/\s+/);
    const figure = (attributes, label, caption, wide = false) => `<figure class="cx-figure${wide ? ' cx-wide' : ''}"><div class="stage" ${attributes}>${canvas(`${label}, running`)}</div>${caption ? `<figcaption>${caption}</figcaption>` : ''}</figure>`;
    if (kind === 'look') {
        const [slug, name] = args[0].split('/'), found = components.find(c => c.slug === slug), look = name ? found?.looks.find(l => l.slug === name) : found?.looks[0];
        if (!look) throw new Error(`a page asks for the look ${args[0]}, which is not there`);
        const label = look.name === 'Plain' ? found.name : `${found.name}: ${look.name.toLowerCase()}`;
        return figure(`data-live="look" data-looks="${root}docs/${slug}/looks.json" data-look="${look.slug}"`, label, `<a href="${root}docs/${slug}/#${look.slug}">${e(label)}, with its code</a>`);
    }
    if (kind === 'scene') {
        assets.add(args[0]);
        return figure(`data-live="scene" data-scene="${root}assets/${e(args[0])}"`, args[0], `<a href="${SOURCE}/blob/main/${e(args[0])}"><code>${e(args[0])}</code></a>`);
    }
    if (!['play', 'gallery', 'studio'].includes(kind)) throw new Error(`a page asks for ${said}, which nothing here runs`);
    return figure(`data-live="${kind}"${args.length ? ` data-args="${e(args.join(' '))}"` : ''}`, args[0] ?? kind, '', true);
}

export function componentPage(component, vocabulary) {
    const root = '../../', [first] = component.looks, ops = commandsOf(component, vocabulary);
    const choose = (name, label, options) => `<label>${label}<select data-${name} disabled>${options.map(([value, text, chosen]) => `<option value="${value}"${chosen ? ' selected' : ''}>${e(text)}</option>`).join('')}</select></label>`;
    const code = LANGUAGES.map(({id, name, colour, write}) => `<div class="code" data-lang="${id}" data-tab="${id}" data-code="${id}"><div class="code-head"><span class="code-lang">${name}</span></div><pre tabindex="0"><code class="language-${id}">${highlight(write(first), colour)}</code></pre></div>`).join('\n');
    const content = `<p class="dx-eyebrow">${e(component.group)}</p>
<article class="prose">
<h1>${e(component.name)}</h1>
<p>${e(component.what)}</p>
<section class="cx" data-component="looks.json" aria-label="${e(component.name)}, running">
<div class="stage">${canvas(`${component.name}, running`)}</div>
<div class="cx-bar">${choose('glyphs', 'Drawn with', vocabulary.look.fields.find(f => f.name === 'glyphs').choices.map(g => [g === 'as-drawn' ? '' : g, GLYPHS[g] ?? g, g === 'as-drawn']))}${choose('colors', 'Colours', COLORS.map(([id, name]) => [id, name, id === PALETTE]))}<button type="button" data-again disabled>Play again</button></div>
${component.looks.length > 1 ? `<div class="cx-looks" role="group" aria-label="Looks">${component.looks.map((look, i) => `<button type="button" data-pick="${look.slug}" aria-pressed="${!i}" disabled>${e(look.name)}</button>`).join('')}</div>` : ''}
<h2 id="code">Code</h2>
<p>This draws what runs above. <a href="${root}docs/run/">Run the code</a> says how to start it in each language.</p>
<div class="codegroup" role="group" aria-label="The same screen in ${LANGUAGES.map(l => l.name).join(', ')}">
${code}
</div>
<p data-pack${first.pack ? '' : ' hidden'}>This look comes with the SDK, in a <a href="${root}docs/packs/">pack</a>. Where the pack is registered, one command places it: <code>${first.pack ? e(JSON.stringify({op: 'place', pack: first.pack, component: first.entry, id: first.entry})) : ''}</code></p>
</section>
<h2 id="settings">Settings</h2>
${ops.map(op => settings(vocabulary[op])).join('\n')}
<p>Every element also takes the settings that <a href="${root}docs/scene/">scene documents</a> describe for all of them: its place in the tree, its states and its style rules.</p>
</article>
${pager(root, component.slug)}`;
    const headings = [{level: 2, id: 'code', text: 'Code'}, {level: 2, id: 'settings', text: 'Settings'}, ...ops.map(op => ({level: 3, id: op, text: op}))];
    return docsPageShell({title: `${component.name} | Argand`, description: component.what, root, path: `docs/${component.slug}/`, content, current: component.slug, headings, live: true});
}

export function componentsPage(components) {
    const root = '../../', groups = [...Map.groupBy(components, c => c.group)];
    const content = `<p class="dx-eyebrow">Components</p>
<article class="prose">
<h1>All components</h1>
<p>Each picture is the SDK itself, running in this page. Open one to see its looks, the code that draws it and its settings. They take keys and the pointer.</p>
${groups.map(([group, list]) => `<h2 id="${slugOf(group)}">${e(group)}</h2>
<ul class="cx-tiles">${list.map(c => `<li><div class="stage" data-live="look" data-looks="../${c.slug}/looks.json" data-look="${c.looks[0].slug}">${canvas(`${c.name}, running`)}</div><a href="../${c.slug}/"><b>${e(c.name)}</b><span>${e(c.what)}</span></a></li>`).join('')}</ul>`).join('\n')}
</article>
${pager(root, 'components')}`;
    return docsPageShell({title: 'All components | Argand', description: 'Every Argand component, running in the page, with the code that draws it.', root, path: 'docs/components/', content, current: 'components',
                          headings: groups.map(([group]) => ({level: 2, id: slugOf(group), text: group})), live: true});
}

export function docsIndex() {
    const root = '../';
    const content = `<header class="dx-hero">
<p class="dx-eyebrow">Argand SDK</p>
<h1>Documentation</h1>
<p class="dx-lead">The quickstart builds Field Log, a note-keeping program in C, and explains each part of it. Use the guides and the reference when you need a particular thing. If a page disagrees with the code, the page is wrong. Every page links to its source, so you can correct it.</p>
<p class="dx-actions"><a class="dx-cta" href="quickstart/">Build Field Log</a><a class="dx-ghost" href="overview/">Read the overview</a></p>
</header>
${DOCS.map((group, n) => `<section class="dx-section" aria-labelledby="g${n}">
<h2 id="g${n}">${group.name}</h2>
<ul class="dx-cards">${group.pages.filter(page => !page.component).map(page => `<li><a class="dx-card" href="${page.slug}/"><b>${e(page.title)}</b><span>${e(page.line)}</span></a></li>`).join('')}</ul>
</section>`).join('\n')}`;
    return docsPageShell({title: 'Documentation | Argand', description: 'A quickstart in C, guides for Rust, Go, Python and TypeScript, runnable examples and a reference for each part of Argand.', root, path: 'docs/', content, current: '', headings: [], home: true});
}

// An address that has moved: the page says where to, and the browser goes there by itself.
export function moved(to, {was, now}) {
    const body = `${topbar(ROOT, now, '')}
<main id="content"><section><p class="eyebrow">Moved</p>
<h2>${e(was)} is ${e(now)} now.</h2>
<p class="lede">It is at <a href="${to}">its new address</a>.</p></section></main>`;
    return shell({title: `${now} | Argand`, description: `${was} is ${now} now.`, root: ROOT, path: 'stage/', body, script: false, refresh: to});
}

export function notFound() {
    const body = `${topbar(ROOT, 'Not found', '')}
<main id="content"><section><p class="eyebrow"><b>404</b> Not found</p>
<h2>There is no page at this address.</h2>
<p class="lede">Try the <a href="${ROOT}">front page</a> or search the <a href="${ROOT}docs/">documentation</a>.</p></section></main>`;
    return shell({title: 'Not found | Argand', description: 'There is no page at this address.', root: ROOT, path: '404.html', body, script: false});
}

// The catalogue and the Workshop are the single-file pages tools/gallery
// builds, complete in themselves. On the site they wear the site's colours
// and type, the page tools/gallery calls Gallery is the Catalogue (the
// Gallery here is the hall), and their header leads back to the rest.
const CATALOGUE_STYLE = `<style>
:root { --base: #120a13; --base-2: #1b0f1c; --panel: #1b0f1c; --panel-2: #281629; --line: #452742; --line-2: #633b5d;
        --ink: #fff1ea; --muted: #e2c1d1; --faint: #9d6d90; --accent: #ff8b3d; --teal: #ff8b3d; --violet: #c465f5; --warn: #ff7468;
        --sans: ui-monospace, "SF Mono", "Cascadia Mono", Menlo, Consolas, "DejaVu Sans Mono", monospace; }
body { background: var(--base); font-size: 13px; }
.topbar { background: var(--base); backdrop-filter: none; }
.eyebrow { letter-spacing: .5em; font-weight: 400; background: linear-gradient(90deg, #ff8b3d, #c465f5); -webkit-background-clip: text; background-clip: text; color: transparent; }
.brand-title { font-size: 13px; font-weight: 400; letter-spacing: .5em; text-transform: uppercase; }
.pages a, .pages .nav-current { border-radius: 0; }
* { border-radius: 0 !important; }
</style>`;
const CATALOGUE_SCRIPT = `<script type="module">
const names = {Gallery: 'Catalogue'};
const site = [['../', 'Argand'], ['../gallery/', 'Gallery'], ['../stage/', 'Stage'], ['../docs/', 'Docs']];
const dress = () => {
    const bar = document.querySelector('header.topbar');
    if (!bar || bar.dataset.site) return !!bar;
    bar.dataset.site = '1';
    const eyebrow = bar.querySelector('.eyebrow');
    if (eyebrow) { const a = document.createElement('a'); a.href = '../'; a.className = 'eyebrow'; a.textContent = 'ARGAND'; a.style.textDecoration = 'none'; eyebrow.replaceWith(a); }
    for (const el of bar.querySelectorAll('.brand-title, .pages a, .pages .nav-current')) if (names[el.textContent]) el.textContent = names[el.textContent];
    const nav = bar.querySelector('.pages');
    if (nav) for (const [href, name] of site.slice(1).reverse()) { const a = document.createElement('a'); a.href = href; a.textContent = name; nav.prepend(a); }
    document.title = document.title.replace('Argand Gallery', 'Argand Catalogue');
    return true;
};
if (!dress()) new MutationObserver((_, observer) => { if (dress()) observer.disconnect(); }).observe(document.body, {childList: true, subtree: true});
</script>`;

export function cataloguePatch(html) {
    return html.replaceAll("'Argand-Gallery.html'", "'../catalogue/'").replaceAll("'Argand-Workshop.html'", "'../workshop/'")
        .replaceAll('"Argand-Gallery.html"', '"../catalogue/"').replaceAll('"Argand-Workshop.html"', '"../workshop/"')
        .replace('<title>Argand Gallery</title>', '<title>Argand Catalogue</title>')
        .replace('</head>', () => `${CATALOGUE_STYLE}\n</head>`)
        .replace('</body>', () => `${CATALOGUE_SCRIPT}\n</body>`);
}
