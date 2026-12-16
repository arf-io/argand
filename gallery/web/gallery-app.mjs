// The Gallery: a searchable catalogue (gallery/catalogue.json, embedded by
// the build) of scene documents, each played live by the WASM module with
// play, pause, scrub, parameter controls generated from the registry's
// field tables, and the document's command JSON.
//
// An entry is {id, title, family, description, document | steps, size?,
// timeline: {startUs, endUs, defaultUs, loop}, tags?}. Adding entries and
// registering their callbacks in the module needs no change here.
import {compileArgand, Scene} from './argand.mjs';
import {Playback, catalogSeed, documentSize, documentSteps} from './player.mjs';
import {Stage, describeScene, renderMirror, summarize} from './stage.mjs';
import {Clock} from './loop.mjs';
import {fieldRow, fieldsForm} from './fields.mjs';
import {$, base64Bytes, copyText, h, pageData} from './dom.mjs';
import {appHeader, fitCellWidth, formatTime, showFatal, tabs} from './chrome.mjs';

const isObject = v => v !== null && typeof v === 'object' && !Array.isArray(v);

// Every command object of a document with where it sits: [step] or [step, item].
export function commandsOf(steps) {
    const out = [];
    steps.forEach((s, i) => {
        if (Array.isArray(s)) s.forEach((c, j) => isObject(c) && c.op && out.push({at: [i, j], command: c}));
        else if (isObject(s) && s.op) out.push({at: [i], command: s});
    });
    return out;
}

class Gallery {
    constructor(data, module) {
        this.data = data; this.module = module; this.catalogue = data.catalogue;
        this.entries = this.catalogue.entries; this.entry = null; this.doc = null; this.scene = null;
        this.playback = null; this.selected = null; this.queue = Promise.resolve(); this.family = 'All';
        this.reduced = matchMedia('(prefers-reduced-motion: reduce)').matches;
        this.zoom = 'fit';
        this.clock = new Clock({onTick: t => this.tick(t), onMetrics: m => this.metrics(m)});
    }

    // ---- layout ----
    build() {
        const count = this.entries.length;
        this.search = h('input', {type: 'search', class: 'search', placeholder: `Search ${count} entries`, 'aria-label': 'Search the catalogue',
                                  oninput: () => this.renderList()});
        const families = ['All', ...(this.catalogue.families ?? [...new Set(this.entries.map(e => e.family))])]
            .filter(f => f === 'All' || this.entries.some(e => e.family === f));
        this.chips = h('div', {class: 'chips', role: 'group', 'aria-label': 'Family'},
                       families.map(f => h('button', {type: 'button', class: 'chip', 'aria-pressed': String(f === 'All'), text: f,
                                                      onclick: () => { this.family = f; this.renderList(); }})));
        this.list = h('ul', {class: 'entry-list', 'aria-label': 'Catalogue entries'});
        this.list.addEventListener('keydown', e => {
            if (e.key !== 'ArrowDown' && e.key !== 'ArrowUp') return;
            const buttons = [...this.list.querySelectorAll('button')];
            const i = buttons.indexOf(document.activeElement);
            const next = buttons[Math.min(buttons.length - 1, Math.max(0, i + (e.key === 'ArrowDown' ? 1 : -1)))];
            if (next) { e.preventDefault(); next.focus(); next.click(); }
        });
        this.listCount = h('p', {class: 'list-count', role: 'status'});
        const catalogue = h('nav', {class: 'catalogue', 'aria-label': 'Catalogue'}, this.search, this.chips, this.listCount, this.list);

        this.title = h('h1', {class: 'entry-title'});
        this.meta = h('p', {class: 'entry-meta'});
        this.description = h('p', {class: 'entry-description'});
        const stageFrame = h('div', {class: 'stage-frame'});
        this.stage = new Stage(stageFrame, {label: 'Gallery scene', onInput: () => this.afterInput()});
        this.playButton = h('button', {type: 'button', class: 'play', 'aria-label': 'Play', onclick: () => this.toggle()});
        this.scrub = h('input', {type: 'range', class: 'scrub', min: 0, max: 1000, step: 10, 'aria-label': 'Scene time',
                                 oninput: () => this.scrubTo(+this.scrub.value), onchange: () => this.scrubTo(+this.scrub.value, true)});
        this.timeLabel = h('output', {class: 'time', 'aria-live': 'off'});
        this.endLabel = h('span', {class: 'time end'});
        this.loopBox = h('input', {type: 'checkbox', id: 'loop', checked: true});
        this.reducedBox = h('input', {type: 'checkbox', id: 'reduced', checked: this.reduced,
                                      onchange: () => { this.reduced = this.reducedBox.checked; this.reseek(); }});
        this.zoomSelect = h('select', {'aria-label': 'Cell size', onchange: () => { this.zoom = this.zoomSelect.value; this.fit(); }},
                            ['fit', 5, 6, 8, 10, 12].map(z => h('option', {value: z, text: z === 'fit' ? 'Fit' : `${z} px`})));
        const transport = h('div', {class: 'transport'},
                            this.playButton, this.timeLabel, this.scrub, this.endLabel,
                            h('label', {class: 'toggle'}, this.loopBox, 'Loop'),
                            h('label', {class: 'toggle', title: 'What somebody sees who has asked for less motion. Nothing starts by itself.'},
                              this.reducedBox, 'Reduced motion'),
                            this.zoomSelect);
        this.metricsLine = h('p', {class: 'metrics', 'aria-live': 'off'});
        const viewer = h('main', {class: 'viewer', id: 'main'},
                         h('div', {class: 'viewer-head'}, h('div', {}, this.title, this.meta)),
                         stageFrame, transport, this.metricsLine, this.description, this.stage.status);

        this.elementSelect = h('select', {class: 'element-select', 'aria-label': 'Element', onchange: () => this.selectElement(this.elementSelect.value)});
        this.form = h('div', {class: 'form'});
        this.valuesForm = h('div', {class: 'form values'});
        this.commandView = h('pre', {class: 'code', tabindex: 0, 'aria-label': 'Command JSON'});
        this.documentView = h('pre', {class: 'code', tabindex: 0, 'aria-label': 'Document JSON'});
        this.mirror = h('div', {class: 'mirror'});
        this.editNote = h('p', {class: 'edit-note', role: 'status'});
        const copy = (what, view) => h('button', {type: 'button', class: 'small', text: `Copy ${what}`, onclick: async e => {
            const ok = await copyText(view.textContent);
            e.target.textContent = ok ? 'Copied' : 'Copy failed';
            setTimeout(() => { e.target.textContent = `Copy ${what}`; }, 1200);
        }});
        const panels = tabs('inspector', [
            ['Parameters', h('div', {},
                             h('div', {class: 'panel-row'}, h('label', {class: 'caps', text: 'Element'}), this.elementSelect),
                             this.editNote, this.form,
                             h('h3', {class: 'caps', text: 'Values'}), this.valuesForm,
                             h('div', {class: 'panel-row'}, h('button', {type: 'button', class: 'small', text: 'Revert edits',
                                                                          onclick: () => this.revert()})))],
            ['Command', h('div', {}, h('div', {class: 'panel-row'}, h('span', {class: 'caps', text: 'Selected element'}), copy('command', this.commandView)),
                          this.commandView,
                          h('div', {class: 'panel-row'}, h('span', {class: 'caps', text: 'Whole document'}), copy('document', this.documentView)),
                          this.documentView)],
            ['Scene', h('div', {}, h('p', {class: 'hint', text: 'The same screen in words: its elements, what they say and hold, and which one has the focus.'}),
                        this.mirror)],
        ]);
        const inspector = h('aside', {class: 'inspector', 'aria-label': 'Inspector'}, panels);
        const app = $('#app');
        app.replaceChildren(appHeader('Gallery', `${count} components and effects, drawn by the SDK in this page`),
                            h('div', {class: 'gallery-layout'}, catalogue, viewer, inspector));
        new ResizeObserver(() => this.fit()).observe(stageFrame);
        this.stageFrame = stageFrame;
        this.renderList();
    }

    renderList() {
        const terms = this.search.value.toLowerCase().split(/\s+/).filter(Boolean);
        for (const chip of this.chips.children) chip.setAttribute('aria-pressed', String(chip.textContent === this.family));
        const shown = this.entries.filter(e => (this.family === 'All' || e.family === this.family) &&
            terms.every(t => [e.id, e.title, e.family, e.description, ...(e.tags ?? [])].join(' ').toLowerCase().includes(t)));
        this.listCount.textContent = `${shown.length} of ${this.entries.length}`;
        let family = null;
        const items = [];
        for (const e of shown) {
            if (e.family !== family) { family = e.family; items.push(h('li', {class: 'family', role: 'presentation', text: family})); }
            items.push(h('li', {}, h('button', {type: 'button', class: 'entry', 'aria-current': e === this.entry ? 'true' : null,
                                                dataset: {id: e.id}, onclick: () => this.open(e.id)},
                                     h('span', {class: 'entry-name', text: e.title}), h('span', {class: 'entry-id', text: e.id}))));
        }
        this.list.replaceChildren(...items);
    }

    // ---- scene lifecycle (serialized: a scene is replaced only between calls) ----
    run(task) { this.queue = this.queue.then(task, task); return this.queue; }

    open(id) {
        const entry = this.entries.find(e => e.id === id);
        if (!entry) return Promise.reject(new Error(`no entry ${id}`));
        return this.run(async () => {
            this.clock.pause();
            this.entry = entry;
            this.original = structuredClone(entry.document ?? {steps: entry.steps, size: entry.size});
            this.doc = structuredClone(this.original);
            this.selected = null;
            if (location.hash !== `#${id}`) history.replaceState(null, '', `#${id}`);
            const tl = this.timeline();
            this.scrub.min = tl.startUs / 1000; this.scrub.max = tl.endUs / 1000;
            this.endLabel.textContent = formatTime(tl.endUs);
            this.loopBox.checked = tl.loop !== false;
            this.title.textContent = entry.title;
            const [c, r] = this.size();
            this.meta.replaceChildren(h('span', {class: 'pill', text: entry.family}), ` ${c} × ${r} cells · `,
                                      h('code', {text: entry.source ?? entry.id}));
            this.description.textContent = entry.description ?? '';
            this.renderList();
            await this.rebuild(tl.defaultUs ?? tl.startUs);
            this.renderInspector();
            if (!this.reduced && !navigator.webdriver) this.play();
            else this.updateTransport();
        });
    }

    timeline() {
        const t = this.entry.timeline ?? {};
        const def = t.defaultUs ?? this.doc.timeUs ?? 0;
        return {startUs: t.startUs ?? 0, endUs: t.endUs ?? Math.max(def + 2000000, 4000000), defaultUs: def, loop: t.loop};
    }
    size() { return this.entry.size ?? documentSize(this.doc); }

    // A fresh module instance and scene, the steps up to t, then an advance to t:
    // the native runner's run with --time t.
    async rebuild(timeUs) {
        this.scene?.destroy();
        this.scene = null;
        this.stage.attach(null);
        const [columns, rows] = this.size();
        const scene = await Scene.create(this.module, columns, rows, {catalog: catalogSeed(this.doc)});
        const playback = new Playback(scene, this.doc);
        playback.run(timeUs);
        const r = scene.advance(timeUs, {reduced: this.reduced});
        if (!r.ok) playback.log.push(r);
        this.scene = scene; this.playback = playback; this.clock.timeUs = timeUs;
        this.stage.attach(scene);
        this.fit();
        this.stage.paint();
        const failures = playback.log.filter(x => !x.ok);
        this.stage.status.textContent = failures.length ? `${failures.length} step(s) failed: ${failures[0].error}` : '';
        this.updateTransport();
        this.updateMirror();
    }

    seek(timeUs) { return this.run(() => this.rebuild(timeUs)); }
    reseek() { return this.seek(this.clock.timeUs); }

    scrubTo(ms, final = false) {
        this.clock.pause();
        this.timeLabel.textContent = formatTime(ms * 1000);
        clearTimeout(this.scrubTimer);
        this.scrubTimer = setTimeout(() => this.seek(ms * 1000), final ? 0 : 60);
    }

    tick(timeUs) {
        if (!this.scene || this.pending) return this.clock.timeUs;
        const tl = this.timeline();
        if (timeUs > tl.endUs) {
            if (!this.loopBox.checked) { this.pause(); return tl.endUs; }
            this.pending = true;
            this.seek(tl.startUs).then(() => { this.pending = false; });
            return tl.startUs;
        }
        this.playback.run(timeUs);
        const r = this.scene.advance(timeUs, {reduced: this.reduced});
        if (!r.ok) { this.stage.status.textContent = r.error; this.pause(); return timeUs; }
        this.stage.paint();
        this.updateTransport();
        if (performance.now() - (this.mirrorAt ?? 0) > 1000) this.updateMirror();
        return timeUs;
    }

    play() { this.clock.play(); this.updateTransport(); }
    pause() { this.clock.pause(); this.updateTransport(); }
    toggle() { this.clock.playing ? this.pause() : this.play(); }

    updateTransport() {
        const t = this.clock.timeUs;
        this.playButton.textContent = this.clock.playing ? 'Pause' : 'Play';
        this.playButton.setAttribute('aria-label', this.clock.playing ? 'Pause' : 'Play');
        this.playButton.classList.toggle('playing', this.clock.playing);
        this.scrub.value = t / 1000;
        this.timeLabel.textContent = formatTime(t);
        if (!this.clock.playing) this.metricsLine.textContent = `Paused at ${formatTime(t)}.`;
    }

    metrics(m) {
        this.metricsLine.textContent = `${m.fps.toFixed(0)} frames/s · ${m.simulatedPerSecond.toFixed(2)} s played per s` +
            (m.behindPerSecond > 0.001 ? ` · ${m.behindPerSecond.toFixed(2)} s/s behind, left out` : ' · real time') +
            (m.hiddenSeconds ? ` · ${m.hiddenSeconds.toFixed(1)} s out of sight, not counted` : '');
    }

    fit() {
        if (!this.entry) return;
        const [columns, rows] = this.size();
        const width = this.zoom === 'fit' ? fitCellWidth(this.stageFrame, columns, rows) : +this.zoom;
        this.stage.cells.setCellWidth(width);
    }

    afterInput() {
        this.updateMirror();
        if (!this.clock.playing) this.updateTransport();
    }

    updateMirror() {
        if (!this.scene) return;
        this.mirrorAt = performance.now();
        let live = null;
        try { live = JSON.parse(this.scene.snapshot()).live; } catch { live = null; }
        const description = describeScene(this.scene.info(), live);
        renderMirror(this.mirror, description);
        this.stage.summary.textContent = summarize(description);
    }

    // ---- parameters ----
    help() { return this.helpDoc ??= this.scene.help(); }

    elementCommands() {
        const element = new Set(this.help().operations.filter(o => o.kind === 'element').map(o => o.op));
        return commandsOf(documentSteps(this.doc)).filter(c => element.has(c.command.op) && typeof c.command.id === 'string');
    }

    renderInspector() {
        const commands = this.elementCommands();
        const ids = [...new Set(commands.map(c => c.command.id))];
        if (!this.selected || !ids.includes(this.selected)) {
            // the last element is usually the subject; the first ones are frames and slots
            this.selected = [...ids].reverse().find(id => commands.find(c => c.command.id === id).command.op !== 'box' &&
                                                          commands.find(c => c.command.id === id).command.op !== 'panel') ?? ids[0] ?? null;
        }
        this.elementSelect.replaceChildren(...ids.map(id => {
            const op = commands.find(c => c.command.id === id).command.op;
            return h('option', {value: id, text: `${id} (${op})`, selected: id === this.selected});
        }));
        this.renderForm();
        this.renderValues();
        this.showDocument();
    }

    showDocument() { this.documentView.textContent = JSON.stringify(this.doc, null, 1).slice(0, 200000); }

    selectElement(id) { this.selected = id; this.renderForm(); }

    context() {
        const info = this.scene?.info();
        return {elements: info?.elements.map(e => e.id) ?? [], resources: info?.resources?.map(r => ({id: r.id, op: r.op})) ?? [],
                callbacks: this.help().callbacks};
    }

    renderForm() {
        const mine = this.elementCommands().filter(c => c.command.id === this.selected);
        if (!mine.length) { this.form.replaceChildren(h('p', {class: 'hint', text: 'This entry has no elements.'})); return; }
        const op = this.help().operations.find(o => o.op === mine[0].command.op);
        const merged = Object.assign({}, ...mine.map(c => c.command));
        const common = this.help().commonElementFields.filter(f => f.name !== 'id');
        this.form.replaceChildren(
            h('p', {class: 'op-help'}, h('code', {text: op.op}), ` ${op.help ?? ''}`),
            fieldsForm([...op.fields, ...common], merged, (name, value) => this.edit(mine, name, value), this.context()));
        this.commandView.textContent = JSON.stringify(mine.length === 1 ? mine[0].command : mine.map(c => c.command), null, 1);
    }

    // Edit the command that last sets the field, else the element's first.
    edit(mine, name, value) {
        const target = [...mine].reverse().find(c => name in c.command) ?? mine[0];
        if (value === undefined) delete target.command[name]; else target.command[name] = value;
        this.editNote.textContent = `Edited ${this.selected}.${name}; replayed to ${formatTime(this.clock.timeUs)}.`;
        this.reseek().then(() => { this.renderForm(); this.showDocument(); });
    }

    renderValues() {
        const defs = commandsOf(documentSteps(this.doc)).filter(c => (c.command.op === 'define' || c.command.op === 'set') &&
                                                                     typeof c.command.path === 'string');
        const paths = [...new Set(defs.map(c => c.command.path))];
        if (!paths.length) { this.valuesForm.replaceChildren(h('p', {class: 'hint', text: 'No values.'})); return; }
        this.valuesForm.replaceChildren(...paths.map(path => {
            const ran = defs.filter(c => c.command.path === path && c.at[0] < (this.playback?.next ?? Infinity));
            const target = ran[ran.length - 1] ?? defs.find(c => c.command.path === path);
            const v = target.command.value;
            const type = typeof v === 'boolean' ? 'boolean' : typeof v === 'number' ? 'number'
                : typeof v === 'string' && /^#[0-9a-f]{6}([0-9a-f]{2})?$/i.test(v) ? 'color' : typeof v === 'string' ? 'string' : 'json';
            const field = {name: path, type, help: `${target.command.op} at step ${target.at.join('.')}`};
            return fieldRow(field, v, value => {
                target.command.value = value;
                this.editNote.textContent = `Edited ${path}; replayed to ${formatTime(this.clock.timeUs)}.`;
                this.reseek().then(() => { this.renderValues(); this.showDocument(); });
            }, this.context());
        }));
    }

    revert() {
        this.doc = structuredClone(this.original);
        this.editNote.textContent = 'Edits reverted.';
        this.reseek().then(() => this.renderInspector());
    }
}

async function main() {
    const data = pageData();
    const module = await compileArgand(base64Bytes(data.wasm));
    const gallery = new Gallery(data, module);
    gallery.build();
    const first = gallery.entries.find(e => `#${e.id}` === location.hash) ?? gallery.entries[0];
    // The test and automation surface: everything it reads is the module's own output.
    window.argand = {
        entries: gallery.entries.map(e => ({id: e.id, check: e.check, title: e.title})),
        open: id => gallery.open(id),
        seek: ms => gallery.seek(ms * 1000),
        pause: () => gallery.pause(),
        cells: () => gallery.stage.frame.tsv(gallery.entry.check?.dumpStyle ?? 'raw'),
        frame: () => ({columns: gallery.stage.frame.columns, rows: gallery.stage.frame.rows, timeUs: gallery.scene.time}),
        failures: () => gallery.playback.log.filter(r => !r.ok),
        gallery,
    };
    await gallery.open(first.id);
    document.body.dataset.ready = 'true';
}

main().catch(showFatal);
