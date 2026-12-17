import test from 'node:test';
import assert from 'node:assert/strict';
import {readFileSync, readdirSync, existsSync} from 'node:fs';
import {fileURLToPath} from 'node:url';
import {renderMarkdown, escapeHtml, slug} from '../markdown.mjs';

const html = (src, opts) => renderMarkdown(src, opts).html;

test('escapeHtml escapes the four significant characters', () => {
    assert.equal(escapeHtml(`<a href="x">&</a>`), '&lt;a href=&quot;x&quot;&gt;&amp;&lt;/a&gt;');
});

test('slug is GitHub style and de-duplicates with a per-document set', () => {
    assert.equal(slug('Hello, World! (v2)'), 'hello-world-v2');
    assert.equal(slug('A - B'), 'a---b');
    assert.equal(slug('argand_tree API'), 'argand_tree-api');
    const seen = new Set();
    assert.deepEqual([slug('Usage', seen), slug('Usage', seen), slug('Usage', seen)], ['usage', 'usage-1', 'usage-2']);
});

test('headings h1-h6 carry ids; h2 and h3 carry a self-link', () => {
    assert.equal(html('# One'), '<h1 id="one">One</h1>');
    assert.equal(html('## Two `x`'), '<h2 id="two-x"><a class="anchor" href="#two-x">Two <code>x</code></a></h2>');
    assert.equal(html('### Three'), '<h3 id="three"><a class="anchor" href="#three">Three</a></h3>');
    assert.equal(html('#### Four'), '<h4 id="four">Four</h4>');
    assert.equal(html('##### Five'), '<h5 id="five">Five</h5>');
    assert.equal(html('###### Six ##'), '<h6 id="six">Six</h6>');
    assert.equal(html('#hashtag'), '<p>#hashtag</p>');
    assert.equal(html('# C#'), '<h1 id="c">C#</h1>');
});

test('a link in an h2 does not nest an anchor inside the self-link', () => {
    assert.equal(html('## See [docs](a.md)'), '<h2 id="see-docs"><a class="anchor" href="#see-docs">See docs</a></h2>');
});

test('title and headings return values', () => {
    const r = renderMarkdown('# Title *here*\n\n## A\n\n### B\n\n#### C\n\n## A\n\n# Second');
    assert.equal(r.title, 'Title here');
    assert.deepEqual(r.headings, [
        {level: 2, text: 'A', id: 'a'},
        {level: 3, text: 'B', id: 'b'},
        {level: 2, text: 'A', id: 'a-1'},
    ]);
    assert.equal(renderMarkdown('just text').title, null);
    assert.deepEqual(renderMarkdown('just text').headings, []);
});

test('paragraphs, hard breaks and rules', () => {
    assert.equal(html('one\ntwo\n\nthree'), '<p>one\ntwo</p>\n<p>three</p>');
    assert.equal(html('a  \nb'), '<p>a<br>\nb</p>');
    assert.equal(html('a\\\nb'), '<p>a<br>\nb</p>');
    assert.equal(html('a\n\n---\n\n***\n\n_ _ _\n\nb'), '<p>a</p>\n<hr>\n<hr>\n<hr>\n<p>b</p>');
    assert.equal(html('line one\r\nline two'), '<p>line one\nline two</p>');
});

test('fenced code is escaped and untouched, with or without a language', () => {
    assert.equal(html('```c\nint *a = b<c && d;\n```'), '<pre><code class="language-c">int *a = b&lt;c &amp;&amp; d;\n</code></pre>');
    assert.equal(html('~~~\nplain\n~~~'), '<pre><code>plain\n</code></pre>');
    assert.equal(html('```\n```'), '<pre><code></code></pre>');
});

test('code fences containing Markdown-looking text stay literal', () => {
    const src = '```md\n# Heading\n- item\n**bold** [l](x) | a | b |\n|---|---|\n```\n\nafter';
    assert.equal(html(src), '<pre><code class="language-md"># Heading\n- item\n**bold** [l](x) | a | b |\n|---|---|\n</code></pre>\n<p>after</p>');
    // a longer fence is not closed by a shorter one, and a different character does not close it
    assert.equal(html('````\n```\nx\n```\n````'), '<pre><code>```\nx\n```\n</code></pre>');
    assert.equal(html('```\na\n~~~\nb\n```'), '<pre><code>a\n~~~\nb\n</code></pre>');
    // an unclosed fence runs to the end
    assert.equal(html('```\na\n\nb'), '<pre><code>a\n\nb\n</code></pre>');
});

test('tabs inside code are kept, and tab indents count as four columns', () => {
    assert.equal(html('```go\nfunc f() {\n\treturn x\n}\n```'), '<pre><code class="language-go">func f() {\n\treturn x\n}\n</code></pre>');
    assert.equal(html('- a\n  ```\n  \tx\ty\n  ```'), '<ul>\n<li>a\n<pre><code>\tx\ty\n</code></pre>\n</li>\n</ul>');
    assert.equal(html('\tcode\tx'), '<pre><code>code\tx\n</code></pre>');
    assert.equal(html('- a\n\t- b'), '<ul>\n<li>a\n<ul>\n<li>b</li>\n</ul>\n</li>\n</ul>');
});

test('indented code, which cannot interrupt a paragraph', () => {
    assert.equal(html('    a < b\n\n    c'), '<pre><code>a &lt; b\n\nc\n</code></pre>');
    assert.equal(html('text\n    more text'), '<p>text\nmore text</p>');
});

test('inline code, double-backtick spans and no inline processing inside', () => {
    assert.equal(html('`a *b* <c>`'), '<p><code>a *b* &lt;c&gt;</code></p>');
    assert.equal(html('`` a`b ``'), '<p><code>a`b</code></p>');
    assert.equal(html('use ``` not `x` here'), '<p>use ``` not <code>x</code> here</p>');
    assert.equal(html('`a\\*b`'), '<p><code>a\\*b</code></p>');
});

test('emphasis, strong and strike', () => {
    assert.equal(html('**b** *e* _e_ __s__ ~~x~~'), '<p><strong>b</strong> <em>e</em> <em>e</em> <strong>s</strong> <del>x</del></p>');
    assert.equal(html('**bold `code`** and *a **b***'), '<p><strong>bold <code>code</code></strong> and <em>a <strong>b</strong></em></p>');
});

test('underscores inside identifiers are not emphasis', () => {
    assert.equal(html('call argand_scene_create then argand_scene_destroy'), '<p>call argand_scene_create then argand_scene_destroy</p>');
    assert.equal(html('a_b_c and __init__ and _x_y'), '<p>a_b_c and <strong>init</strong> and _x_y</p>');
    assert.equal(html('void *user, int *cell'), '<p>void *user, int *cell</p>');
    assert.equal(html('2 * 3 * 4'), '<p>2 * 3 * 4</p>');
});

test('links, images, titles and the link rewrite hook', () => {
    assert.equal(html('[t](a.md "T")'), '<p><a href="a.md" title="T">t</a></p>');
    assert.equal(html('![alt *x*](p.png)'), '<p><img src="p.png" alt="alt x"></p>');
    assert.equal(html('[`code` link](a.md#x)'), '<p><a href="a.md#x"><code>code</code> link</a></p>');
    assert.equal(html('[a](f(1).md) and [b](<x y.md>)'), '<p><a href="f(1).md">a</a> and <a href="x y.md">b</a></p>');
    assert.equal(html('[not a link] and [x]'), '<p>[not a link] and [x]</p>');
    const seen = [];
    const rewrite = h => { seen.push(h); return `/site/${h}`; };
    assert.equal(
        html('[![shot](s.png)](s.png) <https://a.org> https://b.org/x', {link: rewrite}),
        '<p><a href="/site/s.png"><img src="/site/s.png" alt="shot"></a> <a href="/site/https://a.org">https://a.org</a> <a href="/site/https://b.org/x">https://b.org/x</a></p>',
    );
    assert.deepEqual(seen.sort(), ['https://a.org', 'https://b.org/x', 's.png', 's.png']);
});

test('autolinks, bare URLs with trailing punctuation, and backslash escapes', () => {
    assert.equal(html('<https://a.org/x_y>'), '<p><a href="https://a.org/x_y">https://a.org/x_y</a></p>');
    assert.equal(html('see https://a.org/p_q_r. Next (https://b.org/c).'),
        '<p>see <a href="https://a.org/p_q_r">https://a.org/p_q_r</a>. Next (<a href="https://b.org/c">https://b.org/c</a>).</p>');
    assert.equal(html('\\*not em\\* \\# \\`x\\` a\\_b'), '<p>*not em* # `x` a_b</p>');
    assert.equal(html('a & b < c > d "q"'), '<p>a &amp; b &lt; c &gt; d &quot;q&quot;</p>');
});

test('dangerous link targets are neutralised', () => {
    assert.equal(html('[x](javascript:alert(1))'), '<p><a href="#">x</a></p>');
    assert.equal(html('[x](JaVaScRiPt:alert(1))'), '<p><a href="#">x</a></p>');
    assert.equal(html('[x](&#106;avascript:alert(1))'), '<p><a href="&amp;#106;avascript:alert(1)">x</a></p>');
    assert.equal(html('[x](a.md)', {link: () => 'javascript:evil()'}), '<p><a href="#">x</a></p>');
    assert.equal(html('![x](data:text/html;base64,AAAA)'), '<p><img src="#" alt="x"></p>');
});

test('raw HTML: an allow-list of bare tags passes, everything else is escaped', () => {
    assert.equal(html('a<br>b <kbd>Ctrl</kbd> H<sub>2</sub>O x<sup>2</sup> <br/>'), '<p>a<br>b <kbd>Ctrl</kbd> H<sub>2</sub>O x<sup>2</sup> <br></p>');
    assert.equal(html('<em>a</em> <strong>b</strong> <code>c</code>'), '<p><em>a</em> <strong>b</strong> <code>c</code></p>');
    assert.equal(html('<details>\n<summary>More</summary>\n\ntext\n\n</details>'),
        '<details>\n<summary>More</summary>\n<p>text</p>\n</details>');
    assert.equal(html('<script>alert(1)</script>'), '<p>&lt;script&gt;alert(1)&lt;/script&gt;</p>');
    assert.equal(html('<kbd onclick="x()">k</kbd> <img src=x onerror=y> <SCRIPT src=z>'),
        '<p>&lt;kbd onclick=&quot;x()&quot;&gt;k</kbd> &lt;img src=x onerror=y&gt; &lt;SCRIPT src=z&gt;</p>');
    assert.equal(html('<id> and <argand/abi.h>'), '<p>&lt;id&gt; and &lt;argand/abi.h&gt;</p>');
    assert.ok(!/<script/i.test(html('x <ScRiPt>y</ScRiPt> `<script>` ```\n<script>\n```')));
});

test('unordered, ordered and nested lists, tight', () => {
    assert.equal(html('- a\n- b\n  - c\n  - d\n- e'),
        '<ul>\n<li>a</li>\n<li>b\n<ul>\n<li>c</li>\n<li>d</li>\n</ul>\n</li>\n<li>e</li>\n</ul>');
    assert.equal(html('1. one\n2. two\n3. three'), '<ol>\n<li>one</li>\n<li>two</li>\n<li>three</li>\n</ol>');
    assert.equal(html('3. x\n4. y'), '<ol start="3">\n<li>x</li>\n<li>y</li>\n</ol>');
    assert.equal(html('* a\n* b'), '<ul>\n<li>a</li>\n<li>b</li>\n</ul>');
});

test('nested lists at 2, 3 and 4 space indents, and lazy continuation lines', () => {
    const nested = '<ul>\n<li>a\n<ul>\n<li>b</li>\n</ul>\n</li>\n</ul>';
    for (const indent of [2, 3, 4]) assert.equal(html(`- a\n${' '.repeat(indent)}- b`), nested);
    assert.equal(html('1. a\n  - b\n2. c'), '<ol>\n<li>a\n<ul>\n<li>b</li>\n</ul>\n</li>\n<li>c</li>\n</ol>');
    assert.equal(html('1. first line\n   continues here\n2. two'), '<ol>\n<li>first line\ncontinues here</li>\n<li>two</li>\n</ol>');
    assert.equal(html('- a\ncontinues\n- b'), '<ul>\n<li>a\ncontinues</li>\n<li>b</li>\n</ul>');
    assert.equal(html('text\n- a\n- b'), '<p>text</p>\n<ul>\n<li>a</li>\n<li>b</li>\n</ul>');
});

test('loose lists, multi-paragraph items, code and tables inside items', () => {
    assert.equal(html('- a\n\n- b'), '<ul>\n<li>\n<p>a</p>\n</li>\n<li>\n<p>b</p>\n</li>\n</ul>');
    assert.equal(html('- a\n\n  more\n- b'), '<ul>\n<li>\n<p>a</p>\n<p>more</p>\n</li>\n<li>\n<p>b</p>\n</li>\n</ul>');
    assert.equal(html('1. run:\n\n   ```sh\n   make\n\n   make test\n   ```\n2. done'),
        '<ol>\n<li>\n<p>run:</p>\n<pre><code class="language-sh">make\n\nmake test\n</code></pre>\n</li>\n<li>\n<p>done</p>\n</li>\n</ol>');
    assert.equal(html('- a\n  ```\n  x\n  ```\n- b'), '<ul>\n<li>a\n<pre><code>x\n</code></pre>\n</li>\n<li>b</li>\n</ul>');
    assert.equal(html('- item\n\n  | a | b |\n  |---|---|\n  | 1 | 2 |\n\n  after'),
        '<ul>\n<li>\n<p>item</p>\n<div class="table"><table><thead><tr><th>a</th><th>b</th></tr></thead><tbody><tr><td>1</td><td>2</td></tr></tbody></table></div>\n<p>after</p>\n</li>\n</ul>');
    assert.equal(html('- a\n\nnext paragraph'), '<ul>\n<li>a</li>\n</ul>\n<p>next paragraph</p>');
    assert.equal(html('- a\n\n1. b'), '<ul>\n<li>a</li>\n</ul>\n<ol>\n<li>b</li>\n</ol>');
});

test('task items', () => {
    assert.equal(html('- [ ] todo\n- [x] done\n- plain'),
        '<ul>\n<li class="task-list-item"><input type="checkbox" disabled> todo</li>\n'
        + '<li class="task-list-item"><input type="checkbox" disabled checked> done</li>\n<li>plain</li>\n</ul>');
});

test('blockquotes nest and hold other blocks', () => {
    assert.equal(html('> a\n> b'), '<blockquote>\n<p>a\nb</p>\n</blockquote>');
    assert.equal(html('> # T\n>\n> - x\n>\n> > inner\n\nafter'),
        '<blockquote>\n<h1 id="t">T</h1>\n<ul>\n<li>x</li>\n</ul>\n<blockquote>\n<p>inner</p>\n</blockquote>\n</blockquote>\n<p>after</p>');
    assert.equal(html('> a\nlazy'), '<blockquote>\n<p>a\nlazy</p>\n</blockquote>');
    assert.equal(html('> ```\n> x\n> ```'), '<blockquote>\n<pre><code>x\n</code></pre>\n</blockquote>');
});

test('tables: alignment, inline cells, escaped pipes, short and long rows', () => {
    assert.equal(
        html('| L | C | R | N |\n|:---|:---:|---:|---|\n| `a` | **b** | [c](d.md) | e |'),
        '<div class="table"><table><thead><tr><th align="left">L</th><th align="center">C</th><th align="right">R</th><th>N</th></tr></thead>'
        + '<tbody><tr><td align="left"><code>a</code></td><td align="center"><strong>b</strong></td><td align="right"><a href="d.md">c</a></td><td>e</td></tr></tbody></table></div>',
    );
    assert.equal(
        html('a | b\n--- | ---\nx \\| y | `p\\|q`'),
        '<div class="table"><table><thead><tr><th>a</th><th>b</th></tr></thead><tbody><tr><td>x | y</td><td><code>p|q</code></td></tr></tbody></table></div>',
    );
    assert.equal(
        html('| a | b |\n|---|---|\n| `|x|` | y `a|b` |'),
        '<div class="table"><table><thead><tr><th>a</th><th>b</th></tr></thead><tbody><tr><td><code>|x|</code></td><td>y <code>a|b</code></td></tr></tbody></table></div>',
    );
    assert.equal(
        html('| a | b |\n|---|---|\n| only\n| 1 | 2 | 3 |'),
        '<div class="table"><table><thead><tr><th>a</th><th>b</th></tr></thead><tbody><tr><td>only</td><td></td></tr><tr><td>1</td><td>2</td></tr></tbody></table></div>',
    );
    assert.equal(html('| a | b |\n|---|---|\n\nafter'), '<div class="table"><table><thead><tr><th>a</th><th>b</th></tr></thead></table></div>\n<p>after</p>');
    assert.equal(html('a | b\n---\nc'), '<p>a | b</p>\n<hr>\n<p>c</p>');
    assert.equal(html('text\n| a | b |\n|---|---|\n| 1 | 2 |').startsWith('<p>text</p>\n<div class="table">'), true);
});

// ---- the real inputs ----

const root = fileURLToPath(new URL('../../', import.meta.url));
const read = rel => readFileSync(root + rel, 'utf8');
const inputs = [
    ...readdirSync(root + 'docs').filter(f => f.endsWith('.md')).map(f => `docs/${f}`),
    'README.md', 'apps/exhibits/README.md', 'gallery/README.md',
    ...readdirSync(root + 'bindings').map(d => `bindings/${d}/README.md`).filter(p => existsSync(root + p)),
];

// header-separator rows (a pipe, a run of dashes, nothing else) outside code fences
function countTables(src) {
    let fence = null, n = 0;
    for (const line of src.split('\n')) {
        const f = /^\s*(`{3,}|~{3,})/.exec(line);
        if (f && !fence) fence = f[1][0];
        else if (f && fence === f[1][0] && !/[^`~\s]/.test(line.replace(/[`~]/g, ''))) fence = null;
        else if (!fence && line.includes('|') && /-{3}/.test(line) && /^[\s|:-]+$/.test(line)) n++;
    }
    return n;
}

test('the real documentation inputs were found', () => {
    assert.ok(inputs.length >= 20, `only found ${inputs.length} files`);
});

for (const rel of inputs) {
    test(`renders ${rel}`, () => {
        const src = read(rel);
        const {html: out, title, headings} = renderMarkdown(src);
        assert.ok(out.length > 0, 'empty html');
        const prose = out.replace(/<pre>[\s\S]*?<\/pre>/g, '');
        assert.ok(!prose.includes('```'), 'literal fence left outside <pre>');
        assert.ok(!/<script/i.test(out), 'unescaped <script');
        assert.equal((out.match(/<table>/g) ?? []).length, countTables(src), 'table count');
        assert.equal(typeof title === 'string' || title === null, true);
        assert.equal(new Set(headings.map(h => h.id)).size, headings.length, 'heading ids are unique');
        // nothing that looks like unrendered Markdown survives outside code
        const text = prose.replace(/<code>[\s\S]*?<\/code>/g, '').replace(/<[^>]+>/g, '');
        const stray = /`|~~|\*\*\S|\]\([^)]*\)|\|---/;
        assert.ok(!stray.test(text), `unrendered markup in ${rel}: ${text.match(new RegExp(`.{0,30}(${stray.source}).{0,30}`))?.[0]}`);
    });
}

test('a quote that opens with a bold Note, Warning or Tip is a callout', () => {
    assert.equal(html('> **Note** read this\n> and this'),
        '<blockquote class="callout callout-note">\n<p class="callout-title">Note</p>\n<p>read this\nand this</p>\n</blockquote>');
    assert.equal(html('> **Warning:** it bites'),
        '<blockquote class="callout callout-warning">\n<p class="callout-title">Warning</p>\n<p>it bites</p>\n</blockquote>');
    assert.equal(html('> **Tip**\n>\n> first\n>\n> second'),
        '<blockquote class="callout callout-tip">\n<p class="callout-title">Tip</p>\n<p>first</p>\n<p>second</p>\n</blockquote>');
    assert.match(html('> **tip.** lower case'), /callout-tip/);
});

test('GitHub alert lines make callouts, keeping the blocks under them', () => {
    assert.equal(html('> [!NOTE]\n> text with `code`'),
        '<blockquote class="callout callout-note">\n<p class="callout-title">Note</p>\n<p>text with <code>code</code></p>\n</blockquote>');
    assert.match(html('> [!warning]\n> - a\n> - b'), /callout-warning">\n<p class="callout-title">Warning<\/p>\n<ul>/);
    assert.match(html('> [!IMPORTANT]\n> x'), /callout-important/);
    assert.match(html('> [!CAUTION]\n> x'), /callout-caution/);
    assert.match(html('> [!TIP]'), /callout-tip">\n<p class="callout-title">Tip<\/p>\n<\/blockquote>/);
});

test('other quotes stay plain quotes', () => {
    for (const src of ['> Notes on this', '> **Notes** on this', '> a **Note** in the middle', '> [!NOTES]\n> x', '> [!BOGUS]\n> x', '> *Note* x',
                       'text\n\n> [!NOTE] same line']) {
        assert.ok(!html(src).includes('callout'), src);
    }
    assert.equal(html('> a\n> b'), '<blockquote>\n<p>a\nb</p>\n</blockquote>');
});

test('a callout nested in a quote or a list item is still a callout', () => {
    assert.match(html('> > **Note** inner'), /^<blockquote>\n<blockquote class="callout callout-note">/);
    assert.match(html('- item\n\n  > **Tip** in a list'), /<blockquote class="callout callout-tip">/);
});

test('the programs in the README are files the tests build and run: examples/disk.c and the Python Signal meter', () => {
    const at = path => readFileSync(fileURLToPath(new URL(`../../${path}`, import.meta.url)), 'utf8');
    const blocks = language => [...at('README.md').matchAll(new RegExp('^```' + language + '\\n([\\s\\S]*?)^```$', 'gm'))].map(m => m[1]);
    assert.deepEqual(blocks('c'), [at('examples/disk.c')]);
    assert.deepEqual(blocks('python'), [at('bindings/python/examples/signal_meter.py')]);
});
