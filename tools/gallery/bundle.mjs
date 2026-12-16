// A small bundler for gallery/web: the ES modules an entry imports,
// in dependency order, each in its own function scope, as one script.
// The modules keep to a strict subset, checked here: imports are
// `import {a, b as c} from './m.mjs';` at the start of a line, exports are
// `export function|async function|class|const|let NAME` or `export {a, b}`,
// and import.meta and cycles are not used.
import {readFileSync} from 'node:fs';
import {join} from 'node:path';

const IMPORT = /^import\s*\{([^}]*)\}\s*from\s*'\.\/([\w-]+\.mjs)';?[ \t]*$/gm;
const DECLARED = /^export\s+(?:async\s+)?(function\*?|class|const|let)\s+([A-Za-z_$][\w$]*)/gm;
const LIST = /^export\s*\{([^}]*)\};?[ \t]*$/gm;

const id = file => '__' + file.replace(/\W/g, '_');

export function bundle(dir, entry) {
    const order = [], state = new Map();
    const visit = (file, from) => {
        if (state.get(file) === 'done') return;
        if (state.get(file) === 'open') throw new Error(`bundle: import cycle through ${file} from ${from}`);
        state.set(file, 'open');
        const text = readFileSync(join(dir, file), 'utf8');
        for (const m of text.matchAll(IMPORT)) visit(m[2], file);
        state.set(file, 'done');
        order.push([file, text]);
    };
    visit(entry, null);
    const parts = [];
    for (const [file, text] of order) {
        const exported = [];
        let body = text.replace(IMPORT, (_, names, from) => {
            const list = names.split(',').map(s => s.trim()).filter(Boolean)
                .map(s => s.replace(/^([\w$]+)\s+as\s+([\w$]+)$/, '$1: $2'));
            return `const {${list.join(', ')}} = ${id(from)};`;
        });
        body = body.replace(DECLARED, (all, kind, name) => { exported.push(name); return all.replace(/^export\s+/, ''); });
        body = body.replace(LIST, (_, names) => {
            for (const n of names.split(',').map(s => s.trim()).filter(Boolean)) exported.push(n.replace(/^(\S+)\s+as\s+(\S+)$/, '$2: $1'));
            return '';
        });
        const stray = body.match(/^\s*(import|export)\b.*$/m) || body.match(/import\.meta/);
        if (stray) throw new Error(`bundle: ${file}: unsupported module syntax: ${stray[0].trim()}`);
        parts.push(`// ---- ${file}\nconst ${id(file)} = (() => {\n${body}\nreturn {${exported.join(', ')}};\n})();`);
    }
    return `"use strict";\n${parts.join('\n')}\n`;
}
