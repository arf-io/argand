// Markdown to HTML for the documentation site: the GitHub-flavoured subset
// the SDK's own Markdown files use, with no dependencies.
//
// Blocks are parsed line by line; containers (block quotes, list items)
// strip their prefix and recurse. Inline spans are parsed by pulling out
// everything that must not be touched again (escapes, code, autolinks,
// allowed tags, links, images) into a stash, escaping what is left,
// applying emphasis to the escaped text, and putting the stash back.
// Raw HTML is not passed through except a short list of bare tags.

const TAGS = new Set(['br', 'kbd', 'sub', 'sup', 'details', 'summary', 'code', 'em', 'strong']);
const WORD = String.raw`[\p{L}\p{N}_]`;

export function escapeHtml(s) {
    return String(s).replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;');
}

const unescapeHtml = s => s.replace(/&lt;/g, '<').replace(/&gt;/g, '>').replace(/&quot;/g, '"').replace(/&amp;/g, '&');
const plain = html => unescapeHtml(html.replace(/<[^>]*>/g, ''));

// `seen` (a Set) is the per-document state that makes ids unique: the second
// "Usage" becomes usage-1, the third usage-2. Without it slug is a pure function.
export function slug(text, seen) {
    const base = text.toLowerCase().replace(/[^\p{L}\p{M}\p{N}_ -]/gu, '').replace(/ /g, '-') || 'section';
    if (!seen) return base;
    let id = base;
    for (let n = 1; seen.has(id); n++) id = `${base}-${n}`;
    seen.add(id);
    return id;
}

// ---- inline ----

const SPAN = /\\([!-\/:-@\[-`{-~])|(?<!`)(`+)(?!`)([\s\S]*?[^`])\2(?!`)/g;
const DEST = /^\(\s*(<[^>\n]*>|(?:[^\s()]|\([^\s()]*\))*)(?:\s+("[^"]*"|'[^']*'))?\s*\)/;
const UNSAFE = /^(?:javascript|vbscript|data):(?!image\/(?:png|gif|jpe?g|webp);)/i;
const EMPHASIS = [
    [/\*\*(?=\S)([\s\S]*?\S)\*\*/g, 'strong'],
    [new RegExp(`(?<!${WORD})__(?=\\S)([\\s\\S]*?\\S)__(?!${WORD})`, 'gu'), 'strong'],
    [/~~(?=\S)([\s\S]*?\S)~~/g, 'del'],
    [/\*(?=[^\s*])([\s\S]*?[^\s*])\*/g, 'em'],
    [new RegExp(`(?<!${WORD})_(?=[^\\s_])([\\s\\S]*?[^\\s_])_(?!${WORD})`, 'gu'), 'em'],
];

function href(target, st) {
    const h = st.link(target);
    return escapeHtml(UNSAFE.test(h.replace(/[\u0000- ]+/g, '')) ? '#' : h);
}

function closing(s, open) {
    for (let depth = 0, i = open; i < s.length; i++) {
        if (s[i] === '[') depth++;
        else if (s[i] === ']' && --depth === 0) return i;
    }
    return -1;
}

// Stash entries are final HTML, but may mention earlier entries (a link
// holding an image), so restoring repeats until no placeholder is left.
const restore = (s, stash) => {
    while (s.includes('\0')) s = s.replace(/\0(\d+)\0/g, (_, n) => stash[n]);
    return s;
};

function links(s, st, stash, inLink) {
    let out = '', i = 0;
    for (;;) {
        const open = s.indexOf('[', i);
        if (open < 0) break;
        const close = closing(s, open);
        const m = close < 0 ? null : DEST.exec(s.slice(close + 1));
        const img = open > i && s[open - 1] === '!';
        if (!m || (inLink && !img)) { out += s.slice(i, open + 1); i = open + 1; continue; }
        const text = s.slice(open + 1, close);
        const raw = x => unescapeHtml(restore(x, stash));
        const dest = href(raw(m[1].startsWith('<') ? m[1].slice(1, -1) : m[1]), st);
        const title = m[2] ? ` title="${escapeHtml(raw(m[2].slice(1, -1)))}"` : '';
        const inner = spans(text, st, stash, true);
        const html = img
            ? `<img src="${dest}" alt="${escapeHtml(plain(restore(inner, stash)))}"${title}>`
            : `<a href="${dest}"${title}>${inner}</a>`;
        out += s.slice(i, img ? open - 1 : open) + `\0${stash.push(html) - 1}\0`;
        i = close + 1 + m[0].length;
    }
    return out + s.slice(i);
}

function spans(s, st, stash, inLink = false) {
    s = links(s, st, stash, inLink);
    if (!inLink) s = s.replace(/(?<![\w\/])https?:\/\/[^\s<>\0]+/g, m => {
        let u = m;
        const count = c => u.split(c).length - 1;
        while (/[.,:;!?*_~'"]$/.test(u) || (u.endsWith(')') && count(')') > count('('))) u = u.slice(0, -1);
        return `\0${stash.push(`<a href="${href(u, st)}">${escapeHtml(u)}</a>`) - 1}\0${m.slice(u.length)}`;
    });
    s = escapeHtml(s).replace(/(?: {2,}|\\)\n/g, '<br>\n').replace(/ +\n/g, '\n');
    for (const [re, tag] of EMPHASIS) s = s.replace(re, `<${tag}>$1</${tag}>`);
    return s;
}

function inline(src, st) {
    const stash = [];
    const put = html => `\0${stash.push(html) - 1}\0`;
    let s = src.replace(SPAN, (_, esc, ticks, code) => {
        if (esc) return put(escapeHtml(esc));
        code = code.replace(/\n/g, ' ');
        if (/^ .* $/.test(code) && /[^ ]/.test(code)) code = code.slice(1, -1);
        return put(`<code>${escapeHtml(code)}</code>`);
    });
    s = s.replace(/<(https?:\/\/[^\s<>]+)>/g, (_, u) => put(`<a href="${href(u, st)}">${escapeHtml(u)}</a>`));
    s = s.replace(/<(\/?)([a-z]+)\s*\/?>/gi, (m, close, tag) => {
        tag = tag.toLowerCase();
        if (!TAGS.has(tag)) return m;
        return put(tag === 'br' ? '<br>' : `<${close}${tag}>`);
    });
    return restore(spans(s, st, stash), stash);
}

// ---- blocks ----

const HEADING = /^ {0,3}(#{1,6})(?:[ \t]+(.*?))?(?:[ \t]+#+)?[ \t]*$/;
const HR = /^ {0,3}([-*_])(?: *\1){2,} *$/;
const QUOTE = /^ {0,3}>/;
const DELIM = /^ {0,3}\|?[ \t]*:?-+:?[ \t]*(?:\|[ \t]*:?-+:?[ \t]*)*\|?[ \t]*$/;

// Indentation in columns (a tab advances to the next multiple of 4), and the
// inverse: strip that many columns, leaving the rest of a half-used tab as
// spaces. Tabs inside code keep their bytes.
function indentOf(line) {
    let c = 0;
    for (const ch of line) {
        if (ch === ' ') c++;
        else if (ch === '\t') c += 4 - (c % 4);
        else break;
    }
    return c;
}

function dedent(line, cols) {
    let c = 0, i = 0;
    while (i < line.length && c < cols && (line[i] === ' ' || line[i] === '\t')) {
        c += line[i++] === '\t' ? 4 - (c % 4) : 1;
        if (c > cols) return ' '.repeat(c - cols) + line.slice(i);
    }
    return line.slice(i);
}

function fenceOpen(line) {
    const m = /^( {0,3})(`{3,}|~{3,})(.*)$/.exec(line);
    if (!m || (m[2][0] === '`' && m[3].includes('`'))) return null;
    return {indent: m[1].length, ch: m[2][0], n: m[2].length, lang: m[3].trim().split(/\s+/)[0]};
}

// A list marker line: kind separates lists ("-" vs "*", "." vs ")"); col is
// where the item's content starts, so deeper lines belong to the item.
function marker(line) {
    const m = /^( {0,3})([-*+]|(\d{1,9})([.)]))([ \t]+|$)(.*)$/.exec(line);
    if (!m) return null;
    const gap = m[5].length;
    const keep = gap === 0 || gap > 4 ? 1 : gap;
    return {
        indent: m[1].length, kind: m[4] ?? m[2], start: m[3] === undefined ? null : Number(m[3]),
        col: m[1].length + m[2].length + keep, text: ' '.repeat(Math.max(0, gap - keep)) + m[6],
    };
}

function startsBlock(line) {
    const m = marker(line);
    return fenceOpen(line) || HEADING.test(line) || HR.test(line) || QUOTE.test(line)
        || (m && m.text.trim() && (m.start === null || m.start === 1));
}

// Splits on unescaped pipes. A pipe inside a code span does not split (the
// docs write `|x|` unescaped; strict GFM would cut the cell there).
const cells = line => {
    const spans = [];
    let s = line.trim().replace(/(?<!`)(`+)(?!`)[\s\S]*?[^`]\1(?!`)/g, m => `\0${spans.push(m) - 1}\0`);
    if (s.startsWith('|')) s = s.slice(1);
    if (/(?<!\\)\|$/.test(s)) s = s.slice(0, -1);
    return s.split(/(?<!\\)\|/).map(c => c.trim().replace(/\0(\d+)\0/g, (_, n) => spans[n]).replace(/\\\|/g, '|'));
};

const isTable = (lines, i) => i + 1 < lines.length && lines[i].includes('|') && lines[i + 1].includes('|')
    && DELIM.test(lines[i + 1]) && cells(lines[i]).length === cells(lines[i + 1]).length;

function table(lines, i, st) {
    const head = cells(lines[i]);
    const align = cells(lines[i + 1]).map(c => (c.startsWith(':') ? (c.endsWith(':') ? 'center' : 'left') : c.endsWith(':') ? 'right' : ''));
    const cell = (tag, text, n) => `<${tag}${align[n] ? ` align="${align[n]}"` : ''}>${inline(text, st)}</${tag}>`;
    const rows = [];
    for (i += 2; i < lines.length && lines[i].trim() && !startsBlock(lines[i]); i++) {
        const row = cells(lines[i]);
        rows.push(head.map((_, n) => row[n] ?? ''));
    }
    const header = `<thead><tr>${head.map((c, n) => cell('th', c, n)).join('')}</tr></thead>`;
    const body = rows.length ? `<tbody>${rows.map(r => `<tr>${r.map((c, n) => cell('td', c, n)).join('')}</tr>`).join('')}</tbody>` : '';
    return [`<div class="table"><table>${header}${body}</table></div>`, i];
}

// A tight item shows its paragraphs bare; a loose one wraps them in <p>.
function item(kids, tight, classes) {
    let s = '';
    kids.forEach(b => { s += tight && b.text !== undefined ? b.text : `\n${b.html}`; });
    if (kids.length && !(tight && kids.at(-1).text !== undefined)) s += '\n';
    return `<li${classes}>${s}</li>`;
}

function list(lines, i, st) {
    const first = marker(lines[i]);
    const items = [];
    let loose = false;
    while (i < lines.length) {
        const m = marker(lines[i]);
        if (!m || m.kind !== first.kind || HR.test(lines[i])) break;
        const body = [m.text];
        let blank = false;
        for (i++; i < lines.length; i++) {
            const l = lines[i];
            const mk = marker(l);
            if (!l.trim()) { blank = true; body.push(''); continue; }
            if (indentOf(l) >= m.col) body.push(dedent(l, m.col));
            else if (mk && mk.indent > m.indent) body.push(l.trimStart());
            else if (!blank && !mk && !startsBlock(l) && !isTable(lines, i)) body.push(l.trimStart());
            else break;
            blank = false;
        }
        let trailing = 0;
        while (body.at(-1) === '') { body.pop(); trailing++; }
        const task = /^\[([ xX])\] +/.exec(body[0]);
        if (task) body[0] = body[0].slice(task[0].length);
        const kids = blocks(body, st);
        if (kids.loose) loose = true;
        if (task && kids[0]?.text !== undefined) {
            const box = `<input type="checkbox" disabled${task[1] === ' ' ? '' : ' checked'}> `;
            kids[0].text = box + kids[0].text;
            kids[0].html = kids[0].html.replace('<p>', `<p>${box}`);
        }
        items.push({kids, classes: task ? ' class="task-list-item"' : ''});
        const next = i < lines.length && marker(lines[i]);
        if (next && next.kind === first.kind && !HR.test(lines[i])) { if (trailing) loose = true; }
        else i -= trailing;
    }
    const tag = first.start === null ? 'ul' : 'ol';
    const open = tag === 'ol' && first.start !== 1 ? `<ol start="${first.start}">` : `<${tag}>`;
    return [`${open}\n${items.map(it => item(it.kids, !loose, it.classes)).join('\n')}\n</${tag}>`, i];
}

// A block quote that opens with GitHub's alert line ("[!NOTE]") or with a
// bold Note, Warning or Tip label is a callout. Returns the kind, the title
// and the quote's lines without the label, or null for a plain quote.
const ALERTS = {note: 'Note', tip: 'Tip', important: 'Important', warning: 'Warning', caution: 'Caution'};
function calloutOf(lines) {
    const first = lines[0] ?? '';
    let m = /^[ \t]*\[!(NOTE|TIP|IMPORTANT|WARNING|CAUTION)\][ \t]*$/i.exec(first);
    let rest = null;
    if (!m) {
        m = /^[ \t]*\*\*(Note|Warning|Tip)[:.]?\*\*[:.]?(?:[ \t]+(.*)|[ \t]*)$/i.exec(first);
        if (!m) return null;
        rest = m[2] ?? '';
    }
    const kind = m[1].toLowerCase();
    return {kind, title: ALERTS[kind], lines: rest === null ? lines.slice(1) : (rest ? [rest, ...lines.slice(1)] : lines.slice(1))};
}

// Returns [{html, text?}]; text is a paragraph's bare inline HTML, for tight
// list items. .loose is set when a blank line separated two blocks.
function blocks(lines, st) {
    const out = [];
    out.loose = false;
    let gap = false;
    const add = (html, text) => {
        if (gap && out.length) out.loose = true;
        gap = false;
        out.push({html, text});
    };
    for (let i = 0; i < lines.length;) {
        const line = lines[i];
        let m, f;
        if (!line.trim()) { gap = true; i++; continue; }
        if ((f = fenceOpen(line))) {
            const close = new RegExp(`^ {0,3}${f.ch}{${f.n},}\\s*$`);
            const body = [];
            for (i++; i < lines.length && !close.test(lines[i]); i++) body.push(dedent(lines[i], f.indent));
            i++;
            const cls = f.lang ? ` class="language-${escapeHtml(f.lang)}"` : '';
            add(`<pre><code${cls}>${escapeHtml(body.join('\n'))}${body.length ? '\n' : ''}</code></pre>`);
        } else if ((m = HEADING.exec(line))) {
            const level = m[1].length;
            const html = inline(m[2] ?? '', st);
            const text = plain(html);
            const id = slug(text, st.seen);
            if (level === 1 && st.title === null) st.title = text;
            if (level === 2 || level === 3) st.headings.push({level, text, id});
            const inner = level === 2 || level === 3
                ? `<a class="anchor" href="#${id}">${html.replace(/<\/?a\b[^>]*>/g, '')}</a>` : html;
            add(`<h${level} id="${id}">${inner}</h${level}>`);
            i++;
        } else if (HR.test(line)) {
            add('<hr>');
            i++;
        } else if (QUOTE.test(line)) {
            const inner = [];
            for (; i < lines.length && lines[i].trim() && (QUOTE.test(lines[i]) || !startsBlock(lines[i])); i++) {
                inner.push(QUOTE.test(lines[i]) ? lines[i].replace(/^ {0,3}> ?/, '') : lines[i]);
            }
            const callout = calloutOf(inner);
            const body = blocks(callout ? callout.lines : inner, st).map(b => b.html).join('\n');
            if (callout) add(`<blockquote class="callout callout-${callout.kind}">\n<p class="callout-title">${callout.title}</p>${body ? `\n${body}` : ''}\n</blockquote>`);
            else add(`<blockquote>\n${body}\n</blockquote>`);
        } else if (marker(line)) {
            let html;
            [html, i] = list(lines, i, st);
            add(html);
        } else if (isTable(lines, i)) {
            let html;
            [html, i] = table(lines, i, st);
            add(html);
        } else if (indentOf(line) >= 4) {
            const code = [];
            for (; i < lines.length && (!lines[i].trim() || indentOf(lines[i]) >= 4); i++) code.push(dedent(lines[i], 4));
            while (code.at(-1)?.trim() === '') { code.pop(); }
            add(`<pre><code>${escapeHtml(code.join('\n'))}\n</code></pre>`);
        } else {
            const para = [line.trimStart()];
            for (i++; i < lines.length && lines[i].trim() && !startsBlock(lines[i]) && !isTable(lines, i); i++) {
                para.push(lines[i].trimStart());
            }
            const html = inline(para.join('\n').trimEnd(), st);
            if (para.every(l => /^<\/?(?:details|summary)>/i.test(l))) add(html, html);
            else add(`<p>${html}</p>`, html);
        }
    }
    return out;
}

// text: Markdown source. options.link(href) -> href rewrites link and image targets.
// Returns {html, title, headings}: title is the text of the first h1 (or null);
// headings is [{level, text, id}] for h2 and h3 in document order.
export function renderMarkdown(text, {link = href => href} = {}) {
    const st = {link, title: null, headings: [], seen: new Set()};
    const lines = String(text).replace(/\0/g, '�').split(/\r\n|\r|\n/);
    const html = blocks(lines, st).map(b => b.html).join('\n');
    return {html, title: st.title, headings: st.headings};
}
