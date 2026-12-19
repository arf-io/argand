// Small DOM helpers.
export function h(tag, attributes = {}, ...children) {
    const e = document.createElement(tag);
    for (const [k, v] of Object.entries(attributes ?? {})) {
        if (v === undefined || v === null || v === false) continue;
        if (k === 'class') e.className = v;
        else if (k === 'text') e.textContent = v;
        else if (k.startsWith('on') && typeof v === 'function') e.addEventListener(k.slice(2), v);
        else if (k === 'dataset') Object.assign(e.dataset, v);
        else if (k in e && typeof v !== 'string') e[k] = v;
        else e.setAttribute(k, v === true ? '' : v);
    }
    for (const c of children.flat(Infinity)) if (c !== null && c !== undefined && c !== false) e.append(c);
    return e;
}

// Puts children in parent in place of what it held. Like h(), it leaves out null, undefined and false, which
// replaceChildren would write as those words.
export function fill(parent, ...children) {
    parent.replaceChildren(...children.flat(Infinity).filter(c => c !== null && c !== undefined && c !== false));
    return parent;
}

export const $ = (selector, root = document) => root.querySelector(selector);

let ids = 0;
export const uid = prefix => `${prefix}-${++ids}`;

export async function copyText(text) {
    try {
        await navigator.clipboard.writeText(text);
        return true;
    } catch {
        const area = h('textarea', {class: 'offscreen', 'aria-hidden': 'true'});
        area.value = text;
        document.body.append(area);
        area.select();
        const ok = document.execCommand('copy');
        area.remove();
        return ok;
    }
}

export function download(name, text, type = 'application/json') {
    const url = URL.createObjectURL(new Blob([text], {type}));
    const a = h('a', {href: url, download: name});
    document.body.append(a);
    a.click();
    a.remove();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
}

export function pageData() {
    return JSON.parse(document.getElementById('argand-data').textContent);
}

export function base64Bytes(text) {
    if (Uint8Array.fromBase64) return Uint8Array.fromBase64(text);
    const s = atob(text), out = new Uint8Array(s.length);
    for (let i = 0; i < s.length; i++) out[i] = s.charCodeAt(i);
    return out;
}
