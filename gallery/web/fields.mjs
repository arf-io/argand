// Controls generated from the scene registry's field tables (the help
// document's "fields": name, type, required, list, minimum, maximum,
// choices, default, help, nested fields, callbackKind, resourceOps). Nothing
// here knows an op: a new op or field in the SDK shows up as controls.
//
// fieldsForm(fields, object, onChange, context) returns a form over one
// object; onChange(name, value) reports an edit, value undefined removing
// the field so the op's fallback applies. context lists what reference
// fields can name: {elements: [id], resources: [{id, op}], callbacks:
// [{name, kind}]}.
import {h, uid} from './dom.mjs';

const isObject = v => v !== null && typeof v === 'object' && !Array.isArray(v);
const isDynamic = v => isObject(v) && Object.keys(v).length === 1 && 'expression' in v;

function describe(field) {
    const parts = [];
    if (field.help) parts.push(field.help);
    if (field.choices) parts.push(`One of: ${field.choices.join(', ')}.`);
    if (field.minimum !== undefined && field.type !== 'string' && !field.list) parts.push(`Range ${field.minimum} to ${field.maximum}.`);
    if (field.default !== undefined) parts.push(`Default ${JSON.stringify(field.default)}.`);
    if (field.required) parts.push('Required.');
    return parts.join(' ');
}

function jsonEditor(value, onChange, label, rows = 3) {
    const area = h('textarea', {class: 'json', rows, spellcheck: false, 'aria-label': label});
    area.value = value === undefined ? '' : JSON.stringify(value, null, 1);
    const error = h('p', {class: 'field-error', role: 'alert'});
    const commit = () => {
        const text = area.value.trim();
        if (!text) { error.textContent = ''; onChange(undefined); return; }
        try { const v = JSON.parse(text); error.textContent = ''; onChange(v); }
        catch (e) { error.textContent = `Not JSON: ${e.message}`; }
    };
    area.addEventListener('change', commit);
    return h('div', {class: 'json-field'}, area, error);
}

function colorText(v) {
    if (typeof v === 'number') return '#' + (v >>> 0).toString(16).padStart(6, '0');
    return typeof v === 'string' ? v : '';
}

function control(field, value, onChange, context, id) {
    const fallback = field.default;
    const shown = value !== undefined ? value : fallback;
    if (field.list || isDynamic(value) || ['json', 'expression', 'condition', 'command', 'map', 'tuple'].includes(field.type))
        return jsonEditor(value, onChange, field.name, field.list || field.type === 'tuple' ? 4 : 2);
    switch (field.type) {
    case 'boolean': {
        const box = h('input', {type: 'checkbox', id, checked: !!shown});
        box.addEventListener('change', () => onChange(box.checked));
        return box;
    }
    case 'number': case 'integer': {
        const integer = field.type === 'integer';
        const bounded = Number.isFinite(field.minimum) && Number.isFinite(field.maximum) && field.maximum - field.minimum <= 1e6;
        const step = integer ? 1 : bounded ? Math.max((field.maximum - field.minimum) / 400, 1e-4) : 'any';
        const number = h('input', {type: 'number', id, step, value: shown ?? '', placeholder: fallback ?? ''});
        if (Number.isFinite(field.minimum)) number.min = field.minimum;
        if (Number.isFinite(field.maximum)) number.max = field.maximum;
        const commit = v => {
            if (v === '' || !Number.isFinite(+v)) return onChange(undefined);
            onChange(integer ? Math.round(+v) : +v);
        };
        number.addEventListener('change', () => commit(number.value));
        if (!bounded) return number;
        const range = h('input', {type: 'range', min: field.minimum, max: field.maximum, step, value: shown ?? field.minimum,
                                  'aria-label': `${field.name} slider`, tabindex: -1});
        range.addEventListener('input', () => { number.value = range.value; });
        range.addEventListener('change', () => commit(range.value));
        number.addEventListener('input', () => { range.value = number.value; });
        return h('div', {class: 'range-field'}, range, number);
    }
    case 'choice': {
        const select = h('select', {id}, h('option', {value: '', text: fallback !== undefined ? `default (${fallback})` : 'default'}),
                         (field.choices ?? []).map(c => h('option', {value: c, text: c, selected: c === value})));
        select.addEventListener('change', () => onChange(select.value || undefined));
        return select;
    }
    case 'color': {
        if (isObject(value)) return jsonEditor(value, onChange, field.name, 2);
        const text = colorText(value);
        const picker = h('input', {type: 'color', value: /^#[0-9a-f]{6}/i.test(text) ? text.slice(0, 7) : '#000000',
                                   'aria-label': `${field.name} colour`, tabindex: -1});
        const input = h('input', {type: 'text', id, value: text, placeholder: colorText(fallback) || '#rrggbb', class: 'color-text',
                                  spellcheck: false});
        picker.addEventListener('input', () => {
            const alpha = /^#[0-9a-f]{8}$/i.test(input.value) ? input.value.slice(7) : '';
            input.value = picker.value + alpha;
        });
        picker.addEventListener('change', () => onChange(input.value));
        input.addEventListener('change', () => onChange(input.value.trim() || undefined));
        return h('div', {class: 'color-field'}, picker, input);
    }
    case 'element': case 'resource': {
        const names = field.type === 'element' ? context.elements ?? []
            : (context.resources ?? []).filter(r => !field.resourceOps || field.resourceOps.includes(r.op)).map(r => r.id);
        const select = h('select', {id}, h('option', {value: '', text: 'none'}),
                         [...new Set([...names, ...(typeof value === 'string' ? [value] : [])])]
                             .map(n => h('option', {value: n, text: n, selected: n === value})));
        select.addEventListener('change', () => onChange(select.value || undefined));
        return select;
    }
    case 'callback': {
        const kind = field.callbackKind;
        const names = (context.callbacks ?? []).filter(c => !kind || c.kind === kind).map(c => c.name);
        const current = isObject(value) ? value.callback : value;
        const params = isObject(value) ? value.params : undefined;
        const select = h('select', {id}, h('option', {value: '', text: 'none'}),
                         [...new Set([...names, ...(current ? [current] : [])])]
                             .map(n => h('option', {value: n, text: n, selected: n === current})));
        const parts = [select];
        let latest = params;
        const emit = () => {
            const name = select.value;
            onChange(!name ? undefined : latest !== undefined ? {callback: name, params: latest} : name);
        };
        select.addEventListener('change', emit);
        if (params !== undefined || (context.callbacks ?? []).find(c => c.name === current)?.parameters)
            parts.push(jsonEditor(params, v => { latest = v; emit(); }, `${field.name} params`, 3));
        return h('div', {class: 'callback-field'}, parts);
    }
    default: {
        const multiline = typeof shown === 'string' && shown.includes('\n');
        const input = multiline ? h('textarea', {id, rows: 3}) : h('input', {type: 'text', id, spellcheck: false});
        input.value = typeof value === 'string' ? value : '';
        if (typeof fallback === 'string') input.placeholder = fallback;
        if (field.type === 'glyph') { input.maxLength = 8; input.classList.add('glyph'); }
        input.addEventListener('change', () => onChange(input.value === '' && !field.required ? undefined : input.value));
        return input;
    }
    }
}

export function fieldRow(field, value, onChange, context, depth = 0) {
    const id = uid('field');
    const about = describe(field);
    const reset = value !== undefined && !field.required
        ? h('button', {type: 'button', class: 'reset', title: `Remove ${field.name}: use the op's fallback`,
                       'aria-label': `Reset ${field.name}`, text: '×', onclick: () => onChange(undefined)})
        : null;
    if (field.type === 'object' && !field.list && !isDynamic(value)) {
        const inner = fieldsForm(field.fields ?? [], isObject(value) ? value : {}, (name, v) => {
            const next = {...(isObject(value) ? value : {})};
            if (v === undefined) delete next[name]; else next[name] = v;
            onChange(Object.keys(next).length ? next : undefined);
        }, context, depth + 1);
        return h('details', {class: 'field-group', open: depth === 0 && value !== undefined},
                 h('summary', {}, h('span', {class: 'field-name', text: field.name}),
                   value !== undefined ? h('span', {class: 'set-mark', text: 'set', title: 'This object has values'}) : null,
                   about ? h('span', {class: 'field-help', text: about}) : null),
                 inner, reset ? h('div', {class: 'group-reset'}, reset) : null);
    }
    const help = about ? h('span', {class: 'field-help', id: `${id}-help`, text: about}) : null;
    const input = control(field, value, onChange, context, id);
    const focusable = input.matches?.('input,select,textarea') ? input : input.querySelector?.('input:not([tabindex="-1"]),select,textarea');
    if (focusable && help) focusable.setAttribute('aria-describedby', `${id}-help`);
    if (focusable && !focusable.id) focusable.id = id;
    return h('div', {class: `field field-${field.type}${value !== undefined ? ' is-set' : ''}`},
             h('label', {for: focusable?.id ?? id}, h('span', {class: 'field-name', text: field.name}),
               field.required ? h('span', {class: 'required', text: '*', title: 'required'}) : null),
             h('div', {class: 'field-control'}, input, reset), help);
}

export function fieldsForm(fields, object, onChange, context, depth = 0) {
    return h('div', {class: 'fields'}, fields.map(f => fieldRow(f, object?.[f.name], v => onChange(f.name, v), context, depth)));
}

// A starting value for each required field, from its table alone.
export function requiredDefaults(fields, context) {
    const out = {};
    for (const f of fields) {
        if (!f.required || f.name === 'id') continue;
        if (f.default !== undefined) out[f.name] = f.default;
        else if (f.list) out[f.name] = [];
        else if (f.type === 'resource') { const r = (context.resources ?? []).find(r => !f.resourceOps || f.resourceOps.includes(r.op)); if (r) out[f.name] = r.id; }
        else if (f.type === 'callback') { const c = (context.callbacks ?? []).find(c => c.kind === f.callbackKind); if (c) out[f.name] = c.name; }
        else if (f.type === 'object') out[f.name] = requiredDefaults(f.fields ?? [], context);
        else if (f.type === 'choice') out[f.name] = f.choices?.[0];
        else if (f.type === 'number' || f.type === 'integer') out[f.name] = Number.isFinite(f.minimum) ? Math.max(f.minimum, 0) : 0;
        else if (f.type === 'boolean') out[f.name] = false;
        else if (f.type === 'string') out[f.name] = f.name;
    }
    return out;
}
