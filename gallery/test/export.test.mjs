// Workshop exports run and render what the Workshop renders. For each
// project in gallery/test/projects (a v2 project and an v1 project
// through the importer): the generated C program is configured and built
// against the installed SDK (ARGAND_INSTALL, default install/) and its
// --dump compared cell for cell with the module's render of the same
// project; the generated TypeScript program runs in node over the module
// and is compared the same way. Each at the project's time and later.
import {test} from 'node:test';
import assert from 'node:assert/strict';
import {execFileSync, spawnSync} from 'node:child_process';
import {copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, symlinkSync, writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {pathToFileURL} from 'node:url';
import {compileArgand, Scene} from '../web/argand.mjs';
import {Playback} from '../web/player.mjs';
import {compileProject, createProject, exportProject, exportV1, importProject} from '../web/project.mjs';
import {catalogueStarters, starterFor} from '../web/starters.mjs';
import {CATALOG_VOCABULARY, callbacksUsed, generateC, generateFiles, generateTypeScript} from '../web/codegen.mjs';
import {differing} from './compare.mjs';
import {paths} from './paths.mjs';

const {repo, wasm, install} = paths();
const module = await compileArgand(readFileSync(wasm));
const scratch = mkdtempSync(join(tmpdir(), 'argand-export-'));
process.on('exit', () => rmSync(scratch, {recursive: true, force: true}));
const catalogue = JSON.parse(readFileSync(join(repo, 'gallery', 'catalogue.json'), 'utf8'));
for (const e of catalogue.entries) e.document = JSON.parse(readFileSync(join(repo, e.document), 'utf8'));
const helpScene = await Scene.create(module);
const help = helpScene.help();
helpScene.destroy();
const starters = await catalogueStarters((c, r) => Scene.create(module, c, r), catalogue.entries);

async function render(project, timeUs) {
    const doc = compileProject(project);
    const scene = await Scene.create(module, ...doc.size, {catalog: doc.vocabulary === 'catalog' ? doc.seed : null});
    try {
        const playback = new Playback(scene, doc);
        playback.run(timeUs);
        const r = scene.advance(timeUs);
        assert.ok(r.ok, r.error);
        if (doc.vocabulary !== 'catalog') assert.deepEqual(playback.log.filter(x => !x.ok), [], 'every step succeeds in the module');
        return scene.render().tsv('raw');
    } finally { scene.destroy(); }
}

const projectDir = join(repo, 'gallery', 'test', 'projects');

function checkTerminalGlyphs(output) {
    assert.ok(output.includes('é'), 'terminal output preserves the combining cluster');
    assert.equal(output.split('😀').length - 1, 1, 'a wide glyph appears once in terminal output');
}

function checkTerminalColors(output) {
    assert.ok(output.includes('38;2;216;242;233'), 'terminal output includes the authored foreground color');
    assert.ok(output.includes('48;2;17;23;34'), 'terminal output includes the authored background color');
}

function runOnPty(program, flags, cwd) {
    const runner = 'import os, pty, sys; sys.exit(os.waitstatus_to_exitcode(pty.spawn(sys.argv[1:])))';
    return execFileSync('python3', ['-c', runner, program, ...flags], {
        cwd, encoding: 'utf8', timeout: 10000, env: {...process.env, TERM: 'xterm-256color'},
        stdio: ['ignore', 'pipe', 'pipe'],
    });
}

// The v1 presets (catalog-*.v1.json) open in the catalog vocabulary;
// the other v1 fixtures are translated to stock components.
const catalogProjects = readdirSync(projectDir).filter(f => f.startsWith('catalog-') && f.endsWith('.v1.json')).sort();
for (const file of readdirSync(projectDir).filter(f => f.endsWith('.json') && !catalogProjects.includes(f)).sort()) {
    test(`${file}: the C and TypeScript exports render the Workshop's cells`, async () => {
        const {project, warnings} = importProject(readFileSync(join(projectDir, file), 'utf8'), starterFor(starters, help), {stock: true});
        if (file.includes('.v1.')) assert.ok(project.elements.length >= 4, 'the v1 elements were imported');
        // the export reopens as the same project
        assert.deepEqual(importProject(exportProject(project), () => null).project, project);
        assert.deepEqual(callbacksUsed(compileProject(project), help), [], 'the fixture needs only stock vocabulary');
        const times = [project.timeUs, project.timeUs + 700000];

        const dir = join(scratch, file.replace(/\W/g, '_'));
        mkdirSync(dir, {recursive: true});
        const files = generateC(project, help);
        assert.deepEqual(JSON.parse(files['project.json']), project);
        for (const [name, text] of Object.entries(files)) writeFileSync(join(dir, name), text);
        execFileSync('cmake', ['-S', dir, '-B', join(dir, 'build'), `-DCMAKE_PREFIX_PATH=${install}`], {stdio: 'pipe'});
        execFileSync('cmake', ['--build', join(dir, 'build')], {stdio: 'pipe'});
        const binary = join(dir, 'build', files['CMakeLists.txt'].match(/add_executable\((\w+)/)[1]);
        assert.ok(existsSync(binary), 'the C program was built');

        const ts = join(dir, 'ts');
        mkdirSync(ts, {recursive: true});
        for (const [name, text] of Object.entries(generateTypeScript(project, help, readFileSync(join(repo, 'gallery', 'web', 'argand.mjs'), 'utf8'))))
            writeFileSync(join(ts, name), text);
        copyFileSync(wasm, join(ts, 'argand.wasm'));

        for (const t of times) {
            const expected = await render(project, t);
            const cOut = join(dir, `c-${t}.tsv`), tsOut = join(dir, `ts-${t}.tsv`);
            execFileSync(binary, ['--time', String(t / 1000), '--dump', cOut], {stdio: 'pipe'});
            execFileSync(process.execPath, [join(ts, 'main.ts'), '--time', String(t / 1000), '--dump', tsOut], {stdio: 'pipe'});
            const c = differing(readFileSync(cOut, 'utf8'), expected), s = differing(readFileSync(tsOut, 'utf8'), expected);
            assert.equal(c.differing.length, 0, `C at ${t} us: ${c.differing.length} of ${c.cells} differ ${JSON.stringify(c.first)}`);
            assert.equal(s.differing.length, 0, `TypeScript at ${t} us: ${s.differing.length} of ${s.cells} differ`);
            const lit = expected.split('\n').filter(l => l && l.split('\t')[2] !== '32').length;
            console.log(`# ${file} at ${t} us: ${c.cells} cells (${lit} with glyphs) equal in C, TypeScript and the module`);
        }
        if (file === 'export-text.v2.json') {
            assert.doesNotMatch(execFileSync(binary, [], {encoding: 'utf8'}), /\x1b\[/);
            for (const output of [runOnPty(binary, [], dir), runOnPty(process.execPath, [join(ts, 'main.ts')], dir)]) {
                checkTerminalGlyphs(output);
                checkTerminalColors(output);
            }
        }
        if (warnings.length) console.log(`# ${file} import notes: ${warnings.join('; ')}`);
    });
}

for (const file of catalogProjects) {
    test(`${file}: opens unchanged in the catalog vocabulary, round-trips and exports as TypeScript`, async () => {
        const text = readFileSync(join(projectDir, file), 'utf8');
        const {project, warnings} = importProject(text, starterFor(starters, help));
        assert.equal(project.vocabulary, 'catalog');
        assert.deepEqual(warnings, [], 'nothing was left out');
        assert.equal(project.elements.length, JSON.parse(text).elements.length);
        assert.equal(exportV1(project), text, 'exported as v1 it is the file it was, byte for byte');
        assert.deepEqual(importProject(exportProject(project), () => null).project, project, 'the v2 export reopens as the same project');
        const id = file.replace(/^catalog-|\.v1\.json$/g, '');
        const doc = compileProject(project);
        const reference = JSON.parse(readFileSync(join(repo, 'catalog', 'scenes', `projects-${id}.json`), 'utf8'));
        assert.deepEqual(doc.steps, reference.steps, 'it compiles to the v1 command sequence (catalog/scenes)');
        assert.equal(doc.seed, reference.seed);
        for (const lang of ['c', 'python', 'go', 'rust'])
            assert.throws(() => generateFiles(project, lang, {help}), {message: CATALOG_VOCABULARY});
        const ts = join(scratch, file.replace(/\W/g, '_'));
        mkdirSync(ts, {recursive: true});
        for (const [name, body] of Object.entries(generateTypeScript(project, help, readFileSync(join(repo, 'gallery', 'web', 'argand.mjs'), 'utf8'))))
            writeFileSync(join(ts, name), body);
        copyFileSync(wasm, join(ts, 'argand.wasm'));
        for (const t of [project.timeUs, reference.timeUs]) {
            const expected = await render(project, t);
            const out = join(ts, `ts-${t}.tsv`);
            execFileSync(process.execPath, [join(ts, 'main.ts'), '--time', String(t / 1000), '--dump', out], {stdio: 'pipe'});
            const d = differing(readFileSync(out, 'utf8'), expected);
            assert.equal(d.differing.length, 0, `TypeScript at ${t} us: ${d.differing.length} of ${d.cells} differ`);
        }
        const scene = await Scene.create(module, ...doc.size, {catalog: doc.seed});
        const playback = new Playback(scene, doc);
        playback.run(reference.timeUs);
        scene.advance(reference.timeUs);
        const rejected = playback.log.map((r, i) => [i, r]).filter(([, r]) => !r.ok);
        const reasons = [...new Set(rejected.map(([i, r]) => `${doc.steps[i].op}: ${r.error.replace(/^\$[^:]*: /, '')}`))];
        const lit = scene.render().tsv().trimEnd().split('\n').filter(l => l.split('\t')[2] !== '32').length;
        scene.destroy();
        console.log(`# ${id} today: ${playback.log.length - rejected.length} of ${playback.log.length} catalog steps drawn, ${lit} glyph cells; rejected: ${reasons.join('; ')}`);
    });
}

const sceneFixture = importProject(readFileSync(join(projectDir, 'export-text.v2.json'), 'utf8'), () => null).project;
const nativeLanguages = ['python', 'go', 'rust'];

test('generated build names avoid reserved targets while project.json preserves the title', () => {
    for (const title of ['test', 'build', 'all', 'con', 'argand', '東京']) {
        const project = createProject({name: title});
        const name = `workshop_${title === '東京' ? 'scene' : title}`;
        const c = generateFiles(project, 'c', {help});
        const go = generateFiles(project, 'go', {help});
        const rust = generateFiles(project, 'rust', {help});
        assert.ok(c['CMakeLists.txt'].includes(`add_executable(${name} main.c)`));
        assert.ok(go['go.mod'].includes(`/${name}\n`));
        assert.ok(rust['Cargo.toml'].includes(`name = "${name}"`));
        for (const files of [c, go, rust]) assert.equal(JSON.parse(files['project.json']).name, title);
    }
});

test('native exports keep authored text separate from host callback fields', () => {
    const project = structuredClone(sceneFixture);
    const name = help.callbacks.find(c => c.kind === 'paint-hook' && !c.stock).name;
    project.elements[0].fields.text = name;
    for (const lang of nativeLanguages) {
        const files = generateFiles(project, lang, {help});
        assert.deepEqual(JSON.parse(files['project.json']), project);
        assert.deepEqual(JSON.parse(files['scene.json']), compileProject(project));
        assert.ok(Object.keys(files).every(file => !file.includes('/')), 'Workshop files download into one directory');
    }
    project.commands.push({op: 'batch', commands: [{op: 'label', id: 'external', parent: '__layers',
        text: 'Host-painted label', paintHook: {callback: name}}]});
    for (const lang of nativeLanguages)
        assert.throws(() => generateFiles(project, lang, {help}), error => error.message.includes(name) && error.message.includes('TypeScript'));
    project.commands[0].commands[0].paintHook = 'unregistered-host-ink';
    for (const lang of nativeLanguages)
        assert.throws(() => generateFiles(project, lang, {help}), error => error.message.includes('unregistered-host-ink') && error.message.includes('own host'));
});

const {ARGAND_GALLERY_PYTHON: python, ARGAND_GALLERY_GO_PROXY: goProxy, ARGAND_GALLERY_RUST_CRATE: rustCrate} = process.env;
const runtimeInputs = {python, go: goProxy, rust: rustCrate};
const runtimeOptions = {python: 'ARGAND_GALLERY_PYTHON', go: 'ARGAND_GALLERY_GO_PROXY', rust: 'ARGAND_GALLERY_RUST_CRATE'};

function buildNativeExport(lang, dir) {
    const options = {cwd: dir, stdio: 'pipe'};
    if (lang === 'python') return [python, [join(dir, 'main.py')]];
    if (lang === 'go') {
        const env = {...process.env, GOWORK: 'off', GOPROXY: pathToFileURL(goProxy).href, GONOPROXY: 'none',
            GOSUMDB: 'off', GOTOOLCHAIN: 'local', CGO_ENABLED: '1'};
        const modulePath = 'github.com/arf-io/argand/bindings/go';
        execFileSync('go', ['mod', 'download', modulePath], {...options, env});
        const config = execFileSync('go', ['run', `${modulePath}/cmd/argand-config@v0.4.0`,
            '-prefix', install, '-components', 'graph,spatial,simulation'], {...options, env});
        const configFile = join(dir, 'cgo.env');
        const binary = join(dir, 'exported');
        writeFileSync(configFile, config);
        execFileSync('sh', ['-ec', '. "$1"\nexec go build -tags "$ARGAND_GO_TAGS" -o "$2" .',
            'build-go-export', configFile, binary], {...options, env});
        return [binary, []];
    }
    symlinkSync(rustCrate, join(dir, 'argand-0.4.0'), 'dir');
    const env = {...process.env, ARGAND_SDK_PREFIX: install};
    const cargo = process.env.ARGAND_GALLERY_CARGO ?? 'cargo';
    const name = readFileSync(join(dir, 'Cargo.toml'), 'utf8').match(/^name = "([^"]+)"$/m)[1];
    const messages = execFileSync(cargo, ['build', '--offline', '--message-format=json'], {...options, env, encoding: 'utf8'});
    const built = messages.split('\n').filter(line => line.startsWith('{')).map(line => JSON.parse(line))
        .find(message => message.reason === 'compiler-artifact' && message.target.name === name && message.executable);
    assert.ok(built, 'Cargo reported the exported program');
    return [built.executable, []];
}

for (const lang of nativeLanguages) {
    test(`${lang} export renders Unicode, the timeline and an empty scene from the installed SDK`, {
        skip: !runtimeInputs[lang] && `set ${runtimeOptions[lang]} to run the installed ${lang} export`,
    }, async () => {
        const before = await render(sceneFixture, sceneFixture.timeUs);
        const after = await render(sceneFixture, 150000);
        assert.ok(before !== after, 'the timeline changes the render at its first step');
        assert.match(before, /\t65533\t/, 'the combining cluster maps to a replacement scalar in TSV');
        assert.match(before, /\t128512\t/, 'the astral glyph has one Unicode scalar');
        const dir = join(scratch, `native-${lang}`);
        mkdirSync(dir);
        const files = generateFiles(sceneFixture, lang, {help});
        for (const [file, text] of Object.entries(files)) writeFileSync(join(dir, file), text);
        assert.deepEqual(JSON.parse(files['project.json']), sceneFixture);
        const [program, args] = buildNativeExport(lang, dir);
        const run = more => execFileSync(program, [...args, ...more], {cwd: dir, stdio: 'pipe'});
        const output = join(dir, 'cells.tsv');
        for (const [flags, expected] of [[[], before], [['--time', '149'], before], [['--time', '150'], after]]) {
            run([...flags, '--dump', output]);
            const delta = differing(readFileSync(output, 'utf8'), expected);
            assert.equal(delta.differing.length, 0, JSON.stringify(delta.first));
        }
        if (lang === 'python') assert.doesNotMatch(run([]).toString('utf8'), /\x1b\[/);
        const terminal = runOnPty(program, args, dir);
        checkTerminalGlyphs(terminal);
        checkTerminalColors(terminal);
        const empty = createProject({name: 'Empty', columns: 8, rows: 3});
        const sceneFile = join(dir, 'scene.json');
        writeFileSync(sceneFile, JSON.stringify(compileProject(empty)));
        run(['--dump', output]);
        assert.equal(differing(readFileSync(output, 'utf8'), await render(empty, 0)).differing.length, 0);
        const bad = compileProject(empty);
        bad.steps.push({op: 'unregistered-host-command'});
        writeFileSync(sceneFile, JSON.stringify(bad));
        const failure = spawnSync(program, [...args, '--dump', join(dir, 'failed.tsv')], {cwd: dir, encoding: 'utf8'});
        assert.equal(failure.status, 1);
        assert.match(failure.stderr, /step 2: .*\$\.op: Unknown operation/);
        assert.ok(!existsSync(join(dir, 'failed.tsv')), 'a rejected step leaves no partial dump');
    });
}
