// What the documentation pages do with a script. Every page reads fully
// without it; this adds the theme toggle, the sidebar drawer, copy buttons,
// language tabs, the outline's scroll-spy and the search palette.
import {words, search, snippet} from './docs-search.mjs?v=cacabf13fcdf';

const $ = (selector, from = document) => from.querySelector(selector);
const $$ = (selector, from = document) => [...from.querySelectorAll(selector)];
const el = (tag, {role, ...props} = {}, ...kids) => {
    const node = Object.assign(document.createElement(tag), props);
    if (role) node.setAttribute('role', role);
    node.append(...kids);
    return node;
};
const root = document.documentElement;
const layout = $('.dx-layout');
const docsRoot = new URL(layout?.dataset.docs ?? './', location.href);
const store = {
    get: key => { try { return localStorage.getItem(key); } catch { return null; } },
    set: (key, value) => { try { localStorage.setItem(key, value); } catch { /* storage can be off */ } },
};
const mac = /Mac|iPhone|iPad/.test(navigator.platform || navigator.userAgent);

// ---- theme ---------------------------------------------------------------
// js/theme.js has already set data-theme from the stored choice or the system.
function theme() {
    const button = $('[data-docs-theme]');
    if (!button) return;
    const set = (name, keep) => {
        root.dataset.theme = name;
        if (keep) store.set('argand-theme', name);
        button.setAttribute('aria-pressed', String(name === 'light'));
        button.title = name === 'light' ? 'Switch to the dark theme' : 'Switch to the light theme';
    };
    set(root.dataset.theme === 'light' ? 'light' : 'dark', false);
    button.hidden = false;
    button.addEventListener('click', () => set(root.dataset.theme === 'light' ? 'dark' : 'light', true));
    // Until the visitor chooses, the system's setting is followed.
    matchMedia('(prefers-color-scheme: light)').addEventListener('change', event => {
        if (!store.get('argand-theme')) set(event.matches ? 'light' : 'dark', false);
    });
}

// ---- the sidebar as a drawer on narrow screens ---------------------------------
function drawer() {
    const button = $('[data-docs-menu]'), nav = $('#dx-nav');
    if (!button || !nav) return;
    const scrim = el('div', {className: 'dx-scrim'});
    document.body.append(scrim);
    const narrow = matchMedia('(max-width: 899.98px)');
    const open = (on, focus = true) => {
        root.classList.toggle('dx-open', on);
        button.setAttribute('aria-expanded', String(on));
        nav.inert = narrow.matches && !on;
        if (on && focus) ($('a[aria-current="page"]', nav) ?? $('a', nav))?.focus();
        else if (!on && focus && nav.contains(document.activeElement)) button.focus();
    };
    button.hidden = false;
    button.addEventListener('click', () => open(!root.classList.contains('dx-open')));
    scrim.addEventListener('click', () => open(false));
    nav.addEventListener('click', event => { if (event.target.closest('a')) open(false, false); });
    document.addEventListener('keydown', event => { if (event.key === 'Escape' && root.classList.contains('dx-open')) { event.preventDefault(); open(false); } });
    narrow.addEventListener('change', () => open(false, false));
    open(false, false);
    // Show the current page in the sidebar without moving the page itself.
    const here = $('a[aria-current="page"]', nav);
    if (here && !narrow.matches) nav.scrollTop = Math.max(0, here.offsetTop - nav.clientHeight / 3);
}

// ---- code: copy buttons and language tabs ------------------------------------------
async function copy(text) {
    try {
        await navigator.clipboard.writeText(text);
        return true;
    } catch {
        // Not a secure context, or the permission was refused: select and copy by hand.
        const area = el('textarea', {value: text, className: 'dx-offscreen'});
        area.setAttribute('readonly', '');
        document.body.append(area);
        area.select();
        const ok = document.execCommand?.('copy') ?? false;
        area.remove();
        return ok;
    }
}

function copyButton(source) {
    const button = el('button', {type: 'button', className: 'dx-copy'}, 'Copy');
    const status = el('span', {className: 'sr-only', role: 'status'});
    let timer = 0;
    button.addEventListener('click', async () => {
        const text = source().textContent;
        const ok = await copy(text);
        button.dataset.state = ok ? 'done' : 'failed';
        button.firstChild.data = ok ? 'Copied' : 'Press Ctrl+C';
        status.textContent = ok ? 'Copied to the clipboard' : 'Copy failed';
        clearTimeout(timer);
        timer = setTimeout(() => { delete button.dataset.state; button.firstChild.data = 'Copy'; status.textContent = ''; }, 1800);
    });
    button.append(status);
    return button;
}

function code() {
    for (const figure of $$('.code')) {
        if (figure.closest('.codegroup.is-tabs')) continue;
        $('.code-head', figure)?.append(copyButton(() => $('pre', figure)));
    }
    let n = 0;
    const groups = $$('.codegroup');
    const chosen = store.get('argand-code-tab');
    for (const group of groups) {
        const figures = $$(':scope > .code', group);
        const id = `dx-tabs-${n++}`;
        const list = el('div', {className: 'dx-tablist', role: 'tablist'});
        list.setAttribute('aria-label', group.getAttribute('aria-label') ?? 'Languages');
        const tabs = figures.map((figure, i) => {
            const tab = el('button', {type: 'button', className: 'dx-tab', role: 'tab', id: `${id}-t${i}`}, $('.code-lang', figure).textContent);
            tab.setAttribute('aria-controls', `${id}-p${i}`);
            figure.id = `${id}-p${i}`;
            figure.setAttribute('role', 'tabpanel');
            figure.setAttribute('aria-labelledby', tab.id);
            tab.dataset.key = figure.dataset.tab;
            list.append(tab);
            return tab;
        });
        const show = (index, focus) => {
            tabs.forEach((tab, i) => {
                tab.setAttribute('aria-selected', String(i === index));
                tab.tabIndex = i === index ? 0 : -1;
                figures[i].hidden = i !== index;
            });
            if (focus) tabs[index].focus();
        };
        const choose = (index, focus) => {
            show(index, focus);
            store.set('argand-code-tab', tabs[index].dataset.key);
            // Other examples follow the language just chosen.
            for (const other of groups) if (other !== group) other.dispatchEvent(new CustomEvent('dx-language', {detail: tabs[index].dataset.key}));
        };
        list.addEventListener('click', event => {
            const i = tabs.indexOf(event.target.closest('.dx-tab'));
            if (i >= 0) choose(i, false);
        });
        list.addEventListener('keydown', event => {
            const at = tabs.indexOf(document.activeElement);
            const to = {ArrowRight: (at + 1) % tabs.length, ArrowLeft: (at - 1 + tabs.length) % tabs.length, Home: 0, End: tabs.length - 1}[event.key];
            if (at < 0 || to === undefined) return;
            event.preventDefault();
            choose(to, true);
        });
        group.addEventListener('dx-language', event => {
            const i = tabs.findIndex(tab => tab.dataset.key === event.detail);
            if (i >= 0) show(i, false);
        });
        group.prepend(el('div', {className: 'dx-tabs'}, list, copyButton(() => $('pre', figures.find(f => !f.hidden)))));
        group.classList.add('is-tabs');
        show(Math.max(0, tabs.findIndex(tab => tab.dataset.key === chosen)), false);
    }
}

// ---- the outline follows the reading position --------------------------------------
function spy() {
    const toc = $('.dx-toc');
    if (!toc || !('IntersectionObserver' in window)) return;
    const links = new Map($$('a', toc).map(a => [decodeURIComponent(a.hash.slice(1)), a]));
    const headings = [...links.keys()].map(id => document.getElementById(id)).filter(Boolean);
    if (!headings.length) return;
    const visible = new Set();
    const update = () => {
        // The first heading in view, else the last one passed.
        const first = headings.find(h => visible.has(h));
        let current = first;
        if (!current) current = [...headings].reverse().find(h => h.getBoundingClientRect().top < 0) ?? headings[0];
        for (const [id, link] of links) {
            if (id === current.id) { link.setAttribute('aria-current', 'location'); }
            else link.removeAttribute('aria-current');
        }
        const active = links.get(current.id);
        if (active && toc.scrollHeight > toc.clientHeight) {
            const top = active.offsetTop, view = toc.scrollTop;
            if (top < view + 40 || top > view + toc.clientHeight - 60) toc.scrollTop = Math.max(0, top - toc.clientHeight / 2);
        }
    };
    const top = parseFloat(getComputedStyle(root).getPropertyValue('--top')) || 54;
    const watch = new IntersectionObserver(entries => {
        for (const entry of entries) entry.isIntersecting ? visible.add(entry.target) : visible.delete(entry.target);
        update();
    }, {rootMargin: `-${top + 12}px 0px -65% 0px`});
    headings.forEach(h => watch.observe(h));
    update();
}

// ---- search ----------------------------------------------------------------------------
// The index is JSON the build wrote beside the pages: [{p: slug, t: title, g: group, s: [[id, heading, text]]}].
let index = null;

function mark(text, terms) {
    const frag = document.createDocumentFragment();
    const pattern = terms.length ? new RegExp(`(${terms.map(t => t.replace(/[.*+?^${}()|[\]\\]/g, '\\$&')).join('|')})`, 'gi') : null;
    text.split(pattern ?? /$^/).forEach((part, i) => frag.append(pattern && i % 2 ? el('mark', {}, part) : part));
    return frag;
}

function palette() {
    const openers = $$('[data-docs-search]');
    if (!openers.length) return;
    const key = $('[data-docs-key]');
    if (key) key.textContent = mac ? '⌘K' : 'Ctrl K';
    const dialog = el('dialog', {className: 'dx-search'});
    dialog.setAttribute('aria-label', 'Search the documentation');
    const input = el('input', {type: 'text', placeholder: 'Search the documentation', autocomplete: 'off', spellcheck: false, id: 'dx-query'});
    input.setAttribute('role', 'combobox');
    input.setAttribute('aria-expanded', 'true');
    input.setAttribute('aria-controls', 'dx-results');
    input.setAttribute('aria-autocomplete', 'list');
    input.setAttribute('aria-label', 'Search the documentation');
    const list = el('ul', {id: 'dx-results', className: 'dx-results', role: 'listbox'});
    list.setAttribute('aria-label', 'Results');
    const status = el('p', {className: 'sr-only', role: 'status'});
    const keys = el('p', {className: 'dx-keys'});
    keys.innerHTML = '<span><kbd>↑</kbd><kbd>↓</kbd>to move</span><span><kbd>↵</kbd>to open</span><span><kbd>Esc</kbd>to close</span>';
    dialog.append(el('div', {className: 'dx-q'}, input), list, status, keys);
    document.body.append(dialog);

    let hits = [], selected = 0, loading = null, last = null;
    const url = hit => new URL(`${hit.page.p}/${hit.id ? `#${hit.id}` : ''}`, docsRoot).href;
    const choose = i => {
        selected = Math.max(0, Math.min(hits.length - 1, i));
        [...list.children].forEach((li, n) => {
            li.setAttribute('aria-selected', String(n === selected));
            if (n === selected) { input.setAttribute('aria-activedescendant', li.id); li.scrollIntoView({block: 'nearest'}); }
        });
    };
    const render = () => {
        const query = input.value;
        const terms = words(query);
        list.replaceChildren();
        input.removeAttribute('aria-activedescendant');
        if (!index) { list.append(el('li', {className: 'dx-empty', role: 'presentation'}, 'Loading the index…')); return; }
        hits = search(index, query);
        if (!terms.length) { list.append(el('li', {className: 'dx-empty', role: 'presentation'}, 'Type to search every page, heading and paragraph.')); status.textContent = ''; return; }
        if (!hits.length) { list.append(el('li', {className: 'dx-empty', role: 'presentation'}, `Nothing found for “${query.trim()}”.`)); status.textContent = 'No results'; return; }
        hits.forEach((hit, n) => {
            const path = el('div', {className: 'dx-hit-path'}, mark(hit.page.t, terms));
            if (hit.heading) path.append(el('span', {}, '›'), mark(hit.heading, terms));
            path.append(el('small', {}, hit.page.g));
            const li = el('li', {id: `dx-hit-${n}`, role: 'option'}, path, el('div', {className: 'dx-hit-text'}, mark(snippet(hit.text, terms), terms)));
            li.addEventListener('pointermove', () => { if (selected !== n) choose(n); });
            li.addEventListener('click', () => go(hit));
            list.append(li);
        });
        status.textContent = `${hits.length} result${hits.length === 1 ? '' : 's'}`;
        choose(0);
    };
    const go = hit => {
        const target = url(hit);
        dialog.close();
        // On the page itself only the fragment changes.
        if (new URL(target).pathname !== location.pathname) location.href = target;
        else if (hit.id) location.hash = hit.id;
        else scrollTo(0, 0);
    };
    const load = () => loading ??= fetch(new URL('search.json', docsRoot)).then(r => { if (!r.ok) throw new Error(r.status); return r.json(); })
        .then(data => { index = data; render(); }).catch(() => { loading = null; list.replaceChildren(el('li', {className: 'dx-empty', role: 'presentation'}, 'The search index could not be loaded.')); });
    const open = () => {
        if (dialog.open) return;
        last = document.activeElement;
        dialog.showModal();
        input.select();
        render();
        load();
    };
    dialog.addEventListener('close', () => { if (last?.isConnected) last.focus(); });
    dialog.addEventListener('click', event => { if (event.target === dialog) dialog.close(); });
    input.addEventListener('input', render);
    input.addEventListener('keydown', event => {
        if (event.key === 'ArrowDown') { event.preventDefault(); choose(selected + 1); }
        else if (event.key === 'ArrowUp') { event.preventDefault(); choose(selected - 1); }
        else if (event.key === 'Home' && event.ctrlKey) { event.preventDefault(); choose(0); }
        else if (event.key === 'End' && event.ctrlKey) { event.preventDefault(); choose(hits.length - 1); }
        else if (event.key === 'Enter' && hits[selected]) { event.preventDefault(); go(hits[selected]); }
    });
    for (const button of openers) { button.hidden = false; button.addEventListener('click', open); }
    document.addEventListener('keydown', event => {
        const typing = event.target.closest?.('input, textarea, select, [contenteditable=""], [contenteditable="true"]');
        if ((event.key === 'k' || event.key === 'K') && (event.metaKey || event.ctrlKey) && !event.altKey) { event.preventDefault(); dialog.open ? dialog.close() : open(); }
        else if (event.key === '/' && !typing && !event.metaKey && !event.ctrlKey && !event.altKey && !dialog.open) { event.preventDefault(); open(); }
    });
    // Warm the index when the visitor shows interest.
    for (const button of openers) button.addEventListener('pointerenter', load, {once: true});
    for (const button of openers) button.addEventListener('focus', load, {once: true});
}

theme();
drawer();
code();
spy();
palette();
