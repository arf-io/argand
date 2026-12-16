// Page chrome shared by the Gallery and the Workshop.
import {h} from './dom.mjs';

export function appHeader(current, subtitle) {
    const link = (name, file) => name === current
        ? h('span', {class: 'nav-current', 'aria-current': 'page', text: name})
        : h('a', {href: file, text: name});
    return h('header', {class: 'topbar'},
             h('a', {class: 'skip', href: '#main', text: 'Skip to the scene'}),
             h('div', {class: 'brand'}, h('span', {class: 'eyebrow', text: 'ARGAND SDK'}), h('span', {class: 'brand-title', text: current})),
             h('p', {class: 'subtitle', text: subtitle}),
             h('nav', {class: 'pages', 'aria-label': 'Pages'}, link('Gallery', 'Argand-Gallery.html'), link('Workshop', 'Argand-Workshop.html')));
}

export function tabs(name, list) {
    const buttons = [], panels = [];
    const select = i => {
        buttons.forEach((b, k) => { b.setAttribute('aria-selected', String(k === i)); b.tabIndex = k === i ? 0 : -1; });
        panels.forEach((p, k) => { p.hidden = k !== i; });
    };
    list.forEach(([label, content], i) => {
        const id = `${name}-${label.toLowerCase().replace(/\W+/g, '-')}`;
        buttons.push(h('button', {type: 'button', role: 'tab', id: `${id}-tab`, 'aria-controls': id, text: label,
                                  onclick: () => select(i),
                                  onkeydown: e => {
                                      const d = e.key === 'ArrowRight' ? 1 : e.key === 'ArrowLeft' ? -1 : 0;
                                      if (!d) return;
                                      const k = (i + d + list.length) % list.length;
                                      select(k); buttons[k].focus();
                                  }}));
        panels.push(h('div', {role: 'tabpanel', id, 'aria-labelledby': `${id}-tab`, class: 'tab-panel', tabindex: 0}, content));
    });
    const root = h('div', {class: 'tabs'}, h('div', {role: 'tablist', class: 'tablist', 'aria-label': name}, buttons), panels);
    select(0);
    root.select = select;
    return root;
}

export function formatTime(us) {
    const ms = Math.max(0, Math.round(us / 1000));
    return `${Math.floor(ms / 1000)}.${String(ms % 1000).padStart(3, '0')} s`;
}

// The largest whole CSS pixel cell width that fits the frame's width.
export function fitCellWidth(container, columns, rows, {min = 3, max = 12, reserve = 270} = {}) {
    const style = getComputedStyle(container);
    const width = container.clientWidth - parseFloat(style.paddingLeft) - parseFloat(style.paddingRight);
    const height = Math.max(240, window.innerHeight - reserve);
    const dpr = window.devicePixelRatio || 1;
    // whole device pixels per cell, in CSS pixels; a row is twice a column wide
    const device = Math.floor(Math.min((width * dpr) / columns, (height * dpr) / (rows * 2)));
    return Math.max(min, Math.min(max, device / dpr));
}

export function showFatal(error) {
    console.error(error);
    const app = document.getElementById('app');
    app.replaceChildren(h('div', {class: 'fatal', role: 'alert'}, h('h1', {text: 'The page could not start'}),
                          h('pre', {text: String(error?.stack ?? error)})));
    document.body.dataset.ready = 'error';
}
