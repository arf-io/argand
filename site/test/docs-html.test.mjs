import test from 'node:test';
import assert from 'node:assert/strict';
import {renderMarkdown} from '../markdown.mjs';
import {decorateCode, guardAddresses, sections, searchIndex, textOf, languageLabel, withinSite} from '../docs-html.mjs';

const doc = md => decorateCode(renderMarkdown(md).html);

test('a code block gets a strip naming its language', () => {
    const out = doc('```sh\nls\n```');
    assert.match(out, /^<div class="code" data-lang="sh"><div class="code-head"><span class="code-lang">Shell<\/span><\/div><pre tabindex="0"><code class="language-sh">ls\n<\/code><\/pre><\/div>$/);
});

test('a block without a language, and an indented one, are labelled Text', () => {
    assert.match(doc('```\nx\n```'), /data-lang="text"><div class="code-head"><span class="code-lang">Text<\/span>/);
    assert.match(doc('    x'), /<span class="code-lang">Text<\/span><\/div><pre tabindex="0"><code>x\n/);
});

test('code text with markup characters survives untouched', () => {
    assert.ok(doc('```c\na < b && "c"\n```').includes('a &lt; b &amp;&amp; &quot;c&quot;\n</code>'));
});

test('adjacent blocks in different binding languages become one tab group', () => {
    const out = doc('```c\nint x;\n```\n\n```rust\nlet x = 1;\n```\n\n```go\nvar x int\n```');
    assert.equal(out.match(/class="codegroup"/g).length, 1);
    assert.equal(out.match(/data-tab="/g).length, 3);
    assert.match(out, /aria-label="The same example in C, Rust, Go"/);
});

test('aliases count as the same language and other blocks do not group', () => {
    assert.ok(!doc('```rs\na\n```\n\n```rust\nb\n```').includes('codegroup'));
    assert.ok(!doc('```c\na\n```\n\n```sh\nb\n```').includes('codegroup'));
    assert.ok(!doc('```c\na\n```\n\ntext between\n\n```rust\nb\n```').includes('codegroup'));
    assert.ok(!doc('```c\na\n```').includes('codegroup'));
});

test('a run stops where a language repeats, and blocks around it stay outside', () => {
    const out = doc('```sh\nx\n```\n\n```c\n1\n```\n\n```py\n2\n```\n\n```c\n3\n```\n\ntail');
    assert.equal(out.match(/class="codegroup"/g).length, 1);
    assert.match(out, /^<div class="code" data-lang="sh">[\s\S]*?<\/div>\n<div class="codegroup"[\s\S]*?Python<\/span>[\s\S]*?<\/div>\n?<div class="code" data-lang="c"[^>]*>[\s\S]*3\n<\/code>[\s\S]*<p>tail<\/p>$/);
});

test('textOf strips tags and entities; sections split at h2 and h3', () => {
    assert.equal(textOf('<p>a &lt; b</p><p>c <code>d</code></p>'), 'a < b c d');
    const html = renderMarkdown('# T\n\nintro\n\n## One\n\nalpha\n\n### Two\n\nbeta `x`\n\n## Three\n\ngamma').html;
    assert.deepEqual(sections(html), [['', '', 'T intro'], ['one', 'One', 'alpha'], ['two', 'Two', 'beta x'], ['three', 'Three', 'gamma']]);
});

test('the search index lists every page with its sections, whole', () => {
    const html = renderMarkdown('# T\n\n## A\n\n' + 'w '.repeat(2000)).html;
    const [page] = searchIndex([{slug: 's', title: 'Title', group: 'G', html}]);
    assert.equal(page.p, 's');
    assert.equal(page.s[1][1], 'A');
    assert.equal(page.s[1][2].length, 3999);
    assert.equal(sections(html, 100)[1][2].length, 100);
    assert.equal(languageLabel('PY'), 'Python');
});

test('a link to the site by its own full address is a link within the site, and no other link changes', () => {
    const at = 'https://argand.dev/', to = (href, up = '../../') => withinSite(href, at, up);
    assert.equal(to('https://argand.dev/'), '../../');
    assert.equal(to('https://argand.dev'), '../../');
    assert.equal(to('https://argand.dev/', ''), './');
    assert.equal(to('https://argand.dev/docs/components/#tables'), '../../docs/components/#tables');
    assert.equal(to('https://argand.dev/gallery/', '../'), '../gallery/');
    for (const other of ['https://argand.development/', 'http://argand.dev.example/', 'https://github.com/arf-io/argand', '../../README.md', '#top', 'QUICKSTART.md', 'https://example.org/?to=https://argand.dev/'])
        assert.equal(to(other), other);
});

test('a word like an e-mail address in code carries the marks that leave it as it is', () => {
    const on = '<!--email_off-->', off = '<!--/email_off-->', marked = guardAddresses('<p><code>go run example.com/tool@v1.2.3</code></p>');
    assert.equal(marked, `<p><code>go run ${on}example.com/tool@v1.2.3${off}</code></p>`);
    assert.equal(guardAddresses(marked), marked, 'marked once');
    assert.equal(textOf(marked), 'go run example.com/tool@v1.2.3', 'what is read and searched is the word alone');
    assert.equal(guardAddresses('<pre><code class="language-sh"><span class="k">npm</span> i a@1.2.3 b@4.5\n</code></pre>'),
        `<pre><code class="language-sh"><span class="k">npm</span> i ${on}a@1.2.3${off} ${on}b@4.5${off}\n</code></pre>`);
    // Not a word like an address, not in code, in a tag, or in a script: all as it was.
    for (const same of ['<code>@decorator</code>', '<code>a @ b.c</code>', '<code>user@host</code>', '<p>someone@example.org</p>', '<code><a href="x@y.z">x</a></code>',
                        '<script>const s = "<code>a@b.c</code>";</script>', '<code></code>'])
        assert.equal(guardAddresses(same), same);
});
