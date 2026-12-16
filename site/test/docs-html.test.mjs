import test from 'node:test';
import assert from 'node:assert/strict';
import {renderMarkdown} from '../markdown.mjs';
import {decorateCode, sections, searchIndex, textOf, languageLabel} from '../docs-html.mjs';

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
