// The SDK's stock effects on the Workshop's shelf. Each family names the op
// and the field that select one of its effects; the names come from the
// scene registry (argand_scene_help), so every effect the SDK registers is on
// the shelf, and a template makes the element that shows it, with the
// resources it needs (made as project commands, named "$<key>", as in
// starters.mjs). The workshop test counts each family against the SDK's own
// enumeration (argand_text_transition_count and the rest).

const INK = '#e3e1cb', DEEP = '#0b1016';
const PALETTE = {colors: ['#3a7d9c', '#59b8b0', '#8fd6c2', '#d9c08a', '#4d6fa3'], background: DEEP, ink: INK};
const FRAME = {size: {columns: 24, rows: 10},
               cells: Array.from({length: 240}, (_, i) => [i % 7 === 3 ? 0x2591 : 0x2588,
                   ['#3a7d9c', '#59b8b0', '#8fd6c2', '#d9c08a', '#4d6fa3'][Math.floor((i % 24) / 5) % 5], DEEP])};
const CAMERA = {position: [0, 8, 40], yaw: 0, pitch: 0};
const VIEW = {background: DEEP, camera: {pose: {position: [0, 10, 48], pitch: -8}}, fovDegrees: 65, nearDepth: 0.15, farDepth: 500};

export const FAMILIES = [
    {family: 'Text transitions', op: 'text-effect', path: ['transition'], count: 'argand_text_transition_count', width: 26, height: 3,
     fields: name => ({text: 'ARGAND NIGHTS', foreground: INK, transition: name, frameUs: 16000})},
    {family: 'Window transitions', op: 'panel-mesh', path: ['meshes', 'transition'], count: 'argand_window_transition_count', width: 40, height: 14,
     resources: [{key: 'frame', op: 'frame', fields: FRAME}],
     fields: name => ({meshes: [{source: '$frame', region: {x: 0, y: 0, columns: 24, rows: 10}, viewport: {x: 0, y: 0, columns: 40, rows: 14},
                                 transition: name, transitionOptions: {width: 22, height: 18, camera: {position: [0, 0, 22]}, repeatUs: 2600000}}],
                       clock: {expression: {time: 'us'}}})},
    {family: 'Window backgrounds', op: 'shade', path: ['background'], count: 'argand_window_background_count', width: 40, height: 12,
     fields: name => ({background: name, backgroundOptions: {palette: PALETTE}, repaintUs: 16666})},
    {family: 'Weather', op: 'layer-view', path: ['paints', 'weather'], count: 'argand_weather_count', width: 40, height: 14,
     fields: name => ({raster: {sampling: 'hybrid'}, background: DEEP,
                       paints: [{weather: name, weatherOptions: {camera: CAMERA, emitter: [0, 8, 0], viewportRows: 14, repeatUs: 3000000}}],
                       frameUs: 16666})},
    {family: 'Surface fields', op: 'layer-view', path: ['draws', 'surfaceField'], count: 'argand_surface_field_count', width: 40, height: 12,
     fields: name => ({raster: {sampling: 'hybrid'}, background: DEEP,
                       draws: [{surfaceField: name, surfaceFieldOptions: {x: 20, y: 6, continuous: true, width: 3}}], frameUs: 16666})},
    {family: 'Skies', op: 'backdrop', path: ['layers', 'field', 'sky'], count: 'argand_sky_count', width: 60, height: 16,
     fields: name => ({layers: [{kind: 'field', field: {sky: name, skyOptions: {background: DEEP}}}], view: VIEW, frameUs: 16666})},
    {family: 'Stage backgrounds', op: 'backdrop', path: ['stage'], count: 'argand_stage_background_count', width: 60, height: 16,
     fields: name => ({stage: name, view: {background: DEEP}, frameUs: 16666})},
    {family: 'Stage inks', op: 'label', resourceOp: 'paint', path: ['stageInk'], count: 'argand_stage_ink_count', width: 30, height: 1,
     resources: name => [{key: 'paint', op: 'paint', fields: {stageInk: name}}, {key: 'ink', op: 'material', fields: {ink: '$paint'}}],
     fields: () => ({text: 'ARGAND NIGHTS', foreground: INK, material: '$ink'})},
    {family: 'Prompt looks', op: 'prompt', path: ['look'], count: 'argand_prompt_material_count', width: 56, height: 14,
     fields: name => ({look: name})},
    // A material colours an element's glyphs (over its foreground), so it is shown on lettering.
    {family: 'Pattern materials', op: 'label', resourceOp: 'material', path: ['stock'], count: 'argand_material_stock_count', width: 30, height: 1,
     resources: name => [{key: 'material', op: 'material', fields: {stock: name}}],
     fields: () => ({text: '\u2588'.repeat(28), foreground: INK, material: '$material'})},
    {family: 'Widget looks', callbacks: true, count: 'argand_widget_look_count', width: 30, height: 6,
     looks: {
         'rule-hue': {op: 'rule', width: 30, height: 1,
                      fields: {foreground: '#59b8b0', pattern: {glyphs: ['─', '·', '_', '‾', '-', '━'], stepUs: 150000}, paintHook: 'rule-hue'}},
         'segment-hue': {op: 'digits', width: 24, height: 5, fields: {value: 2030, face: 'segments', sampling: 'braille', stroke: 1, foreground: '#8fd6c2', ink: 'segment-hue'}},
         'bar-ink': {op: 'plot', width: 28, height: 10,
                     fields: {kind: 'bars', sampling: 'braille', foreground: '#d9c08a', domain: {x: {min: 0, max: 1}, y: {min: 0, max: 1}}, sampleCenters: true,
                              barFill: 1, barGap: 2, barSnap: true, sampleColors: true,
                              data: [{x: 0, y: 0.35}, {x: 0.33, y: 0.8}, {x: 0.67, y: 0.5}, {x: 1, y: 0.95}], ink: 'bar-ink'}},
         'pulse-fill': {op: 'panel', width: 24, height: 6, fields: {fill: '#18222d', paintHook: {callback: 'pulse-fill', params: {color: 0x71c2bc}}}},
     }},
];

// The field of an op (or a resource op) at a path of names, through objects and lists of objects.
function fieldAt(help, op, path) {
    let fields = help.operations.find(o => o.op === op)?.fields ?? [];
    let field = null;
    for (const name of path) {
        field = fields.find(f => f.name === name);
        if (!field) return null;
        fields = field.fields ?? [];
    }
    return field;
}

// Every effect the registry offers: [{family, name, op, width, height, fields, resources}].
export function stockEffects(help) {
    const out = [];
    for (const family of FAMILIES) {
        if (family.callbacks) {
            for (const callback of help.callbacks ?? []) {
                const look = family.looks[callback.name];
                if (callback.stock && look) out.push({family: family.family, name: callback.name, op: look.op, width: look.width, height: look.height,
                                                      fields: structuredClone(look.fields), resources: []});
            }
            continue;
        }
        const field = fieldAt(help, family.resourceOp ?? family.op, family.path);
        const names = Array.isArray(field?.choices) ? field.choices : typeof field?.choices === 'string' ? field.choices.split(/\s+/) : [];
        for (const name of names) {
            const resources = typeof family.resources === 'function' ? family.resources(name) : structuredClone(family.resources ?? []);
            out.push({family: family.family, name, op: family.op, width: family.width, height: family.height, fields: family.fields(name), resources});
        }
    }
    return out;
}
