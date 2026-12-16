// Enough colour to read source at a glance: comments, strings, numbers,
// keywords and calls. One small tokenizer for every language the site shows.
const esc = s => s.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;');

const WORDS = {
    c: 'auto break case char const continue default do double else enum extern float for goto if inline int long register return short signed sizeof static struct switch typedef union unsigned void volatile while bool true false NULL',
    rs: 'as async await break const continue crate dyn else enum extern false fn for if impl in let loop match mod move mut pub ref return self Self static struct super trait true type unsafe use where while',
    go: 'break case chan const continue default defer else fallthrough for func go goto if import interface map package range return select struct switch type var nil true false',
    py: 'and as assert async await break class continue def del elif else except False finally for from global if import in is lambda None nonlocal not or pass raise return True try while with yield',
    ts: 'abstract as async await break case catch class const continue default delete do else enum export extends false finally for from function if implements import in instanceof interface let new null of private protected public readonly return static super switch this throw true try type typeof undefined var void while yield',
    sh: 'if then else elif fi for in do done while case esac function return export local cd',
    cmake: 'add_executable add_library add_subdirectory cmake_minimum_required find_package project set target_link_libraries target_include_directories',
};
const FAMILY = {c: 'c', h: 'c', cpp: 'c', rs: 'rs', rust: 'rs', go: 'go', py: 'py', python: 'py', ts: 'ts', typescript: 'ts', js: 'ts',
                javascript: 'ts', mjs: 'ts', json: 'ts', sh: 'sh', bash: 'sh', shell: 'sh', console: 'sh', zsh: 'sh', cmake: 'cmake',
                toml: 'sh', yaml: 'sh', yml: 'sh'};
const sets = Object.fromEntries(Object.entries(WORDS).map(([k, v]) => [k, new Set(v.split(' '))]));

export function highlight(text, language = '') {
    const family = FAMILY[language.toLowerCase()];
    if (!family) return esc(text);
    const hash = family === 'py' || family === 'sh' || family === 'cmake';
    const slash = family === 'c' || family === 'rs' || family === 'go' || family === 'ts';
    const quotes = family === 'rs' ? '"' : family === 'go' || family === 'ts' ? '"\'`' : '"\'';
    const words = sets[family];
    let out = '', i = 0;
    const span = (cls, s) => { out += `<span class="tok-${cls}">${esc(s)}</span>`; };
    while (i < text.length) {
        const ch = text[i], rest = text.slice(i, i + 3);
        if (slash && rest.startsWith('//')) { const e = text.indexOf('\n', i); const j = e < 0 ? text.length : e; span('c', text.slice(i, j)); i = j; }
        else if (slash && rest.startsWith('/*')) { const e = text.indexOf('*/', i + 2); const j = e < 0 ? text.length : e + 2; span('c', text.slice(i, j)); i = j; }
        else if (hash && ch === '#') { const e = text.indexOf('\n', i); const j = e < 0 ? text.length : e; span('c', text.slice(i, j)); i = j; }
        else if (family === 'c' && ch === '#' && /^#\s*[a-z]+/.test(text.slice(i, i + 20))) {
            const m = /^#\s*[a-z]+/.exec(text.slice(i, i + 20))[0]; span('k', m); i += m.length;
        } else if (family === 'py' && (rest === '"""' || rest === "'''")) {
            const e = text.indexOf(rest, i + 3); const j = e < 0 ? text.length : e + 3; span('s', text.slice(i, j)); i = j;
        } else if (quotes.includes(ch)) {
            let j = i + 1;
            while (j < text.length && text[j] !== ch && (ch === '`' || text[j] !== '\n')) j += text[j] === '\\' ? 2 : 1;
            span('s', text.slice(i, Math.min(j + 1, text.length))); i = Math.min(j + 1, text.length);
        } else if (/[0-9]/.test(ch) && !/[A-Za-z_]/.test(text[i - 1] ?? '')) {
            const m = /^(0x[0-9a-fA-F_]+|[0-9][0-9_]*\.?[0-9_]*(e[+-]?[0-9]+)?)[a-zA-Z]*/.exec(text.slice(i, i + 40))[0]; span('n', m); i += m.length;
        } else if (/[A-Za-z_]/.test(ch)) {
            const m = /^[A-Za-z_][A-Za-z0-9_]*/.exec(text.slice(i, i + 80))[0];
            if (words.has(m)) span('k', m);
            else if (family !== 'sh' && text[i + m.length] === '(') span('f', m);
            else out += esc(m);
            i += m.length;
        } else { out += esc(ch); i++; }
    }
    return out;
}
