// Writes the programs that the component pages show, as files: for the tests, which build and run them, and for anyone who
// wants them all.
//
//     ARGAND_PLAY=build-apps/gallery/argand-play node site/programs.mjs OUT [SLUG/LOOK[:GLYPHS[:PALETTE]]...]
//
// Without names it writes every look. Each has a folder in OUT, SLUG.LOOK, with scene.json and a folder for each language.
import {mkdirSync, writeFileSync} from 'node:fs';
import {dirname, join} from 'node:path';
import {PALETTE, readComponents} from './components.mjs';
import {LANGUAGES, withLook} from './src/js/program.mjs';

const [out, ...names] = process.argv.slice(2);
if (!out) { console.error('usage: node site/programs.mjs OUT [SLUG/LOOK[:GLYPHS[:PALETTE]]...]'); process.exit(2); }
const {components} = await readComponents();
const asked = names.length ? names.map(name => {
    const [path, glyphs, colors] = name.split(':'), [slug, look] = path.split('/');
    const found = components.find(c => c.slug === slug)?.looks.find(l => l.slug === look);
    if (!found) { console.error(`site/programs.mjs: there is no look ${path}`); process.exit(2); }
    return {slug, look: found, glyphs, colors};
}) : components.flatMap(c => c.looks.map(look => ({slug: c.slug, look})));
for (const {slug, look, glyphs, colors} of asked) {
    const shown = {...look, steps: withLook(look.steps, {glyphs, colors, made: PALETTE})};
    for (const {id, file, write} of LANGUAGES) {
        const path = id === 'json' ? join(out, `${slug}.${look.slug}`, file) : join(out, `${slug}.${look.slug}`, id, file);
        mkdirSync(dirname(path), {recursive: true});
        writeFileSync(path, write(shown));
    }
}
console.log(`${asked.length} looks in ${LANGUAGES.length} forms: ${out}`);
