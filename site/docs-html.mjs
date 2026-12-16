// What the documentation pages need after the Markdown is rendered: the
// header strip on code blocks, tabs for one example shown in several
// languages, and the text index the search palette reads.

const LABELS = {
    c: 'C', h: 'C', cpp: 'C++', rs: 'Rust', rust: 'Rust', go: 'Go', golang: 'Go', py: 'Python', python: 'Python',
    ts: 'TypeScript', typescript: 'TypeScript', js: 'JavaScript', javascript: 'JavaScript', mjs: 'JavaScript',
    sh: 'Shell', bash: 'Shell', zsh: 'Shell', shell: 'Shell', console: 'Shell', json: 'JSON', toml: 'TOML',
    yaml: 'YAML', yml: 'YAML', cmake: 'CMake', text: 'Text', txt: 'Text',
};
// The five languages the SDK has bindings or feeds for: consecutive blocks
// in two or more of these are offered as tabs.
const TAB_KEY = {c: 'c', rs: 'rust', rust: 'rust', go: 'go', golang: 'go', py: 'python', python: 'python', ts: 'typescript', typescript: 'typescript'};

export const languageLabel = lang => LABELS[lang.toLowerCase()] ?? lang;

const CODE = /<pre><code(?: class="language-([^"]*)")?>([\s\S]*?)<\/code><\/pre>/g;
const WRAPPED = /<div class="code"[^>]*>[\s\S]*?<\/pre><\/div>/g;

// Wraps every code block in a figure with a strip that names its language
// (the page's script adds the copy button), then gathers runs of adjacent
// blocks in different tab languages into one .codegroup.
export function decorateCode(html) {
    const wrapped = html.replace(CODE, (all, lang = '', body) => {
        const label = lang ? languageLabel(lang) : 'Text';
        const key = TAB_KEY[lang.toLowerCase()];
        return `<div class="code" data-lang="${lang || 'text'}"${key ? ` data-tab="${key}"` : ''}><div class="code-head"><span class="code-lang">${label}</span></div>`
            + `<pre tabindex="0"><code${lang ? ` class="language-${lang}"` : ''}>${body}</code></pre></div>`;
    });
    const found = [...wrapped.matchAll(WRAPPED)].map(m => ({
        at: m.index, end: m.index + m[0].length, html: m[0], key: /^<div class="code"[^>]*? data-tab="([^"]+)"/.exec(m[0])?.[1],
    }));
    let out = '', from = 0;
    for (let i = 0; i < found.length;) {
        let j = i + 1;
        const keys = new Set([found[i].key]);
        // A run: tab-language blocks with nothing but whitespace between them, each a new language.
        while (found[i].key && j < found.length && found[j].key && !keys.has(found[j].key) && !wrapped.slice(found[j - 1].end, found[j].at).trim()) keys.add(found[j++].key);
        if (j - i < 2) { i++; continue; }
        const run = found.slice(i, j);
        const names = run.map(r => languageLabel(r.key));
        out += wrapped.slice(from, run[0].at)
            + `<div class="codegroup" role="group" aria-label="The same example in ${names.join(', ')}">${run.map(r => r.html).join('\n')}</div>`;
        from = run.at(-1).end;
        i = j;
    }
    return out + wrapped.slice(from);
}

// ---- search index ---------------------------------------------------------

const unescape = s => s.replace(/&lt;/g, '<').replace(/&gt;/g, '>').replace(/&quot;/g, '"').replace(/&#39;/g, "'").replace(/&amp;/g, '&');
export const textOf = html => unescape(html
    .replace(/<\/(?:p|li|pre|tr|td|th|h[1-6]|blockquote|div|summary)>|<br>/g, ' ')
    .replace(/<[^>]*>/g, ''))
    .replace(/\s+/g, ' ').trim();

// A page as sections: the text before the first h2 (id ''), then one
// section per h2 or h3, each with the heading, its id and the text under it.
export function sections(html, limit = Infinity) {
    const out = [];
    let id = '', heading = '', at = 0;
    const push = end => {
        const text = textOf(html.slice(at, end));
        if (text || heading) out.push([id, heading, text.length > limit ? text.slice(0, limit) : text]);
    };
    for (const m of html.matchAll(/<h([23]) id="([^"]+)">([\s\S]*?)<\/h\1>/g)) {
        push(m.index);
        id = unescape(m[2]);
        heading = textOf(m[3]);
        at = m.index + m[0].length;
    }
    push(html.length);
    return out;
}

// pages: [{slug, title, group, html}] -> the JSON the palette fetches.
export const searchIndex = pages => pages.map(p => ({p: p.slug, t: p.title, g: p.group, s: sections(p.html)}));
