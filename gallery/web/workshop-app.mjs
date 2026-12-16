// The Workshop: a project editor over the same module. Components come
// from the registry's element ops (the palette is the help document's op
// list, each probed in a scene so ops that need resources or callbacks say
// so); the inspector is generated from the field tables; every edit is
// applied in a fresh trial scene and adopted only when every step succeeds.
import {compileArgand, POINTER, Scene} from './argand.mjs';
import {Playback} from './player.mjs';
import {Stage, describeScene, renderMirror, summarize} from './stage.mjs';
import {Clock} from './loop.mjs';
import {fieldsForm, requiredDefaults} from './fields.mjs';
import {$, base64Bytes, copyText, download, h, pageData} from './dom.mjs';
import {appHeader, fitCellWidth, formatTime, showFatal, tabs} from './chrome.mjs';
import {History, LAYERS, CATALOG_KINDS, ROOT, activationCommand, compileProject, createProject, elementAt, exportProject, exportV1,
        importProject, isCatalog, nextId, catalogOpOf, placeCatalog, rootOf, subtree, validateProject} from './project.mjs';
import {NEEDS, catalogueStarters, placementPlan, starterFor} from './starters.mjs';
import {stockEffects} from './effects.mjs';
import {callbacksUsed, generateFiles} from './codegen.mjs';

const clone = v => structuredClone(v);
const LANGUAGES = [['c', 'C'], ['typescript', 'TypeScript'], ['python', 'Python'], ['go', 'Go'], ['rust', 'Rust']];
// A failed step of a catalog project, by its reason: an edit (or a placed
// element) failing for a reason the project already shows is adopted, one
// that brings a new reason is not.
const failureKey = (doc, i, error) => error;

class Workshop {
    constructor(data, module) {
        this.data = data; this.module = module; this.queue = Promise.resolve(); this.selected = null; this.mode = 'edit';
        this.scene = null; this.warnings = []; this.language = 'c'; this.file = null;
        this.clock = new Clock({onTick: t => this.tick(t)});
    }

    async init() {
        const helpScene = await Scene.create(this.module, 80, 24);
        this.help = helpScene.help();
        // The catalog vocabulary's field tables, for catalog projects' inspector.
        const catalogScene = await Scene.create(this.module, 80, 24, {catalog: 2030});
        this.catalogHelp = catalogScene.help();
        catalogScene.destroy();
        this.elementOps = this.help.operations.filter(o => o.kind === 'element');
        // Every stock effect the registry offers, by family (effects.mjs).
        this.effects = stockEffects(this.help);
        this.starters = await catalogueStarters((c, r) => Scene.create(this.module, c, r), this.data.catalogue.entries);
        this.palette = this.probe(helpScene);
        helpScene.destroy();
        this.build();
        const start = this.demoProject();
        this.history = new History(start);
        if (!await this.apply(start, {commit: false})) await this.apply(createProject(), {commit: false});
        this.renderPalette();
    }

    context() {
        return {elements: this.project?.elements.map(e => e.id) ?? [], callbacks: this.help.callbacks,
                resources: (this.scene?.info()?.resources ?? []).map(r => ({id: r.id, op: r.op}))};
    }

    starter(op) {
        const s = this.starters.byOp.get(op), need = NEEDS[op];
        const o = this.elementOps.find(x => x.op === op);
        if (need) return {fields: clone(need.fields), width: need.width ?? 24, height: need.height ?? 6, needs: need};
        return s ? {fields: clone(s.fields), width: s.width, height: s.height}
                 : {fields: requiredDefaults(o.fields, {callbacks: this.help.callbacks}), width: 24, height: 6};
    }

    // Each element op placed alone on a screen: those that cannot stand on
    // their starting fields (they need a resource, a callback or a provider)
    // are listed with the scene's reason.
    probe(scene) {
        scene.command([{op: 'panel', id: ROOT, fill: '#000000'},
                       {op: 'box', id: LAYERS, parent: ROOT, kind: 'stack'}]);
        return this.elementOps.map(o => {
            const s = this.starter(o.op);
            const plan = placementPlan(o.op, s.fields, s.needs, new Set(), 'probe');
            const ids = plan.elements.map((_, i) => `probe${i}`);
            const slot = {op: 'box', id: 'probe__at', parent: LAYERS, kind: 'stack',
                          item: {columns: {min: s.width, max: s.width, bounded: true}, rows: {min: s.height, max: s.height, bounded: true}}};
            const r = scene.command([...plan.commands, slot,
                                     ...plan.elements.map((e, i) => ({op: e.op, id: ids[i], parent: e.parent === null ? 'probe__at' : ids[e.parent], ...e.fields}))]);
            if (r.ok) scene.command([{op: 'remove', id: 'probe__at'}, ...plan.commands.map(c => ({op: 'remove-resource', id: c.id}))]);
            return {op: o.op, help: o.help ?? '', ok: r.ok, reason: r.ok ? '' : r.error, starter: !!this.starters.byOp.get(o.op) || !!s.needs,
                    needs: [...plan.commands.map(c => c.op), ...plan.elements.filter((_, i) => i !== plan.own).map(e => e.op)]};
        });
    }

    demoProject() {
        const p = createProject({name: 'Workshop demo', columns: 80, rows: 24, background: '#0b1016'});
        // The demo names no callbacks, so its C export runs on the installed SDK alone.
        const callbacks = new Set(this.help.callbacks.map(c => c.name));
        const place = (op, x, y, extra = {}, size = null) => {
            const s = this.starter(op);
            for (const [k, v] of Object.entries(s.fields)) if (callbacks.has(typeof v === 'string' ? v : v?.callback)) delete s.fields[k];
            p.elements.push({id: nextId(p, op), op, name: op, x, y, width: size?.[0] ?? s.width, height: size?.[1] ?? s.height,
                             fields: {...s.fields, ...extra}, activation: []});
        };
        const ok = op => this.palette.find(x => x.op === op)?.ok;
        if (ok('label')) place('label', 3, 1, {text: 'ARGAND WORKSHOP'}, [40, 1]);
        if (ok('button')) place('button', 3, 4, {label: 'Launch'}, [20, 3]);
        if (ok('checkbox')) place('checkbox', 3, 8, {label: 'Telemetry', checked: true}, [24, 3]);
        if (ok('progress')) place('progress', 30, 4, {}, [44, 6]);
        if (ok('plot')) place('plot', 30, 12, {}, [44, 10]);
        if (ok('digits')) place('digits', 3, 12, {}, [24, 10]);
        return p;
    }

    // ---- applying projects ----
    run(task) { this.queue = this.queue.then(task, task); return this.queue; }

    // Build next in a fresh scene; adopt it only if every step succeeded.
    // A catalog project plays in the catalog vocabulary, whose ops are still being
    // completed: its rejected steps are listed, and an edit is adopted
    // unless it adds a failure the project did not have (baseline adopts
    // whatever an import or a new project has).
    apply(next, {commit = true, note = '', timeUs = null, baseline = false} = {}) {
        return this.run(async () => {
            let doc;
            try { doc = compileProject(next); } catch (e) { this.message(e.message, true); return false; }
            const catalog = isCatalog(next);
            const scene = await Scene.create(this.module, doc.size[0], doc.size[1], {catalog: catalog ? doc.seed : null});
            const playback = new Playback(scene, doc);
            const t = timeUs ?? doc.timeUs;
            playback.run(t);
            const r = scene.advance(t);
            if (!r.ok) playback.log.push(r);
            const failures = playback.log.map((x, i) => ({...x, step: i})).filter(x => !x.ok);
            const fresh = catalog && !baseline && this.tolerated && isCatalog(this.project)
                ? failures.filter(f => !this.tolerated.has(failureKey(doc, f.step, f.error))) : catalog && !baseline && !isCatalog(this.project) ? failures : [];
            const blocking = catalog ? fresh : failures;
            if (blocking.length) {
                scene.destroy();
                const e = blocking[0].step < doc.steps.length ? elementAt(next, blocking[0].step) : null;
                this.message(`Not applied: ${e ? `${e.id} (${e.op}): ` : ''}${blocking[0].error}`, true);
                return false;
            }
            this.tolerated = catalog ? new Set([...(baseline || !this.tolerated ? [] : this.tolerated), ...failures.map(f => failureKey(doc, f.step, f.error))]) : null;
            this.rejected = catalog ? failures.map(f => ({step: f.step, op: doc.steps[f.step]?.op ?? 'advance', owner: doc.owners?.[f.step] ?? null, error: f.error})) : [];
            this.scene?.destroy();
            this.scene = scene; this.project = next; this.doc = doc;
            if (commit) this.history.commit(next);
            this.stage.attach(scene);
            this.fit();
            this.stage.paint();
            this.message(note);
            this.refresh();
            return true;
        });
    }

    async edit(mutate, note) {
        const next = clone(this.project);
        mutate(next);
        try { validateProject(next); } catch (e) { this.message(e.message, true); this.refresh(); return false; }
        return this.apply(next, {note});
    }

    async undo() { if (this.history.canUndo) await this.apply(this.history.undo(), {commit: false, note: 'Undone.'}); }
    async redo() { if (this.history.canRedo) await this.apply(this.history.redo(), {commit: false, note: 'Redone.'}); }

    element(id = this.selected) { return this.project.elements.find(e => e.id === id); }

    // Place op: in a catalog project a catalog component kind as the v1 format
    // placed it; otherwise the op's starter, with the resources and parent
    // elements it needs (NEEDS) added alongside.
    // Place one stock effect: the element that shows it, with the resources it needs.
    placeEffect(effect) {
        return this.place(effect.op, {fields: structuredClone(effect.fields), width: effect.width, height: effect.height,
                                      needs: {resources: structuredClone(effect.resources)}});
    }

    // An effect alone on a fresh screen, played: whether the scene takes it, how many cells it draws, and whether it moves.
    async tryEffect(family, name) {
        const effect = this.effects.find(e => e.family === family && e.name === name);
        if (!effect) return {ok: false, error: 'no such effect'};
        const p = createProject({name: 'effect', columns: 60, rows: 18, background: '#0b1016'});
        const plan = placementPlan(effect.op, effect.fields, {resources: effect.resources}, new Set(), 'effect');
        p.commands.push(...plan.commands);
        plan.elements.forEach((e, i) => p.elements.push({id: `effect${i}`, op: e.op, name: e.op, x: 1, y: 1,
            width: Math.min(effect.width, 58), height: Math.min(effect.height, 16), fields: e.fields, activation: []}));
        // The same screen without it, for what it draws.
        const empty = await Scene.create(this.module, 60, 18);
        let blank;
        try {
            const bare = compileProject(createProject({name: 'effect', columns: 60, rows: 18, background: '#0b1016'}));
            new Playback(empty, bare).run(0);
            empty.advance(1400000);
            blank = empty.render().tsv('raw').split('\n');
        } finally { empty.destroy(); }
        const doc = compileProject(p);
        const scene = await Scene.create(this.module, doc.size[0], doc.size[1]);
        try {
            const playback = new Playback(scene, doc);
            playback.run(0);
            const failed = playback.log.find(x => !x.ok);
            if (failed) return {ok: false, error: failed.error};
            const frames = [];
            for (const t of [400000, 1400000]) {
                const r = scene.advance(t);
                if (!r.ok) return {ok: false, error: r.error};
                frames.push(scene.render().tsv('raw'));
            }
            const drawn = frames[1].split('\n').filter((line, i) => line !== blank[i]).length;
            return {ok: true, drawn, moved: frames[0] !== frames[1]};
        } finally { scene.destroy(); }
    }

    place(op, given = null) {
        const {columns, rows} = this.project.viewport;
        const n = this.project.elements.length;
        const spot = (width, height) => [Math.max(0, Math.min(columns - width, 2 + (n * 3) % Math.max(1, columns - width - 2))),
                                         Math.max(0, Math.min(rows - height, 1 + (n * 2) % Math.max(1, rows - height - 1)))];
        if (isCatalog(this.project)) {
            const id = nextId(this.project, op), e = placeCatalog(op, id);
            e.width = Math.min(e.width, columns); e.height = Math.min(e.height, rows);
            [e.x, e.y] = spot(e.width, e.height);
            this.selected = id;
            return this.edit(p => p.elements.push(e), `Placed ${id} (${op}).`).then(ok => ok ? id : null);
        }
        const s = given ?? this.starter(op);
        const width = Math.min(s.width, columns), height = Math.min(s.height, rows);
        const [x, y] = spot(width, height);
        const taken = new Set([...this.project.elements.map(e => e.id), ...this.project.commands.map(c => c.id).filter(Boolean)]);
        const plan = placementPlan(op, s.fields, s.needs, taken, nextId(this.project, op));
        const work = clone(this.project), ids = [];
        const elements = plan.elements.map((e, i) => {
            const id = nextId(work, e.op);
            ids.push(id);
            const element = {id, op: e.op, name: e.op, x, y, width, height, fields: e.fields, activation: []};
            if (e.parent !== null) element.parent = ids[e.parent];
            work.elements.push(element);
            return element;
        });
        const id = ids[plan.own];
        this.selected = id;
        return this.edit(p => { p.commands.push(...plan.commands); p.elements.push(...elements); },
                         `Placed ${id}${elements.length > 1 || plan.commands.length ? ` with ${[...plan.commands.map(c => c.id), ...ids.filter(x => x !== id)].join(', ')}` : ''}.`)
            .then(ok => ok ? id : null);
    }

    select(id) { this.selected = id; this.refresh(); }

    // ---- editing on the stage ----
    // The topmost element under a cell. Elements placed by a parent move
    // with it, so only those placed by the project are hit.
    hit(at) {
        for (let i = this.project.elements.length - 1; i >= 0; i--) {
            const e = this.project.elements[i];
            if (e.parent) continue;
            if (at.x >= e.x && at.x < e.x + e.width && at.y >= e.y && at.y < e.y + e.height) return e;
        }
        return null;
    }

    pointer(kind, at, event) {
        if (this.mode !== 'edit') return false;
        if (kind === 'wheel') return true;
        if (kind === POINTER.DOWN) {
            const selected = this.element();
            const corner = selected && at.x === selected.x + selected.width - 1 && at.y === selected.y + selected.height - 1;
            const target = corner ? selected : this.hit(at);
            this.selected = target?.id ?? null;
            this.drag = target ? {id: target.id, from: at, start: clone(this.project), resize: !!corner,
                                  origin: {x: target.x, y: target.y, width: target.width, height: target.height}} : null;
            this.refresh();
        } else if (kind === POINTER.MOVE && this.drag && event.buttons) {
            const d = this.drag, dx = at.x - d.from.x, dy = at.y - d.from.y;
            const next = clone(d.start), e = next.elements.find(x => x.id === d.id);
            const {columns, rows} = next.viewport;
            if (d.resize) {
                e.width = Math.max(1, Math.min(columns - e.x, d.origin.width + dx));
                e.height = Math.max(1, Math.min(rows - e.y, d.origin.height + dy));
            } else {
                e.x = Math.max(0, Math.min(columns - 1, d.origin.x + dx));
                e.y = Math.max(0, Math.min(rows - 1, d.origin.y + dy));
            }
            this.preview(next);
        } else if (kind === POINTER.UP && this.drag) {
            const d = this.drag;
            this.drag = null;
            (async () => {
                await this.previewDone;
                await this.queue;
                const e = this.element(d.id);
                if (e && JSON.stringify(this.project) !== JSON.stringify(d.start)) {
                    this.history.commit(this.project);
                    this.message(`${d.resize ? 'Resized' : 'Moved'} ${d.id} to ${e.x}, ${e.y} (${e.width} × ${e.height}).`);
                    this.refresh();
                }
            })();
        } else if (kind === POINTER.CANCEL && this.drag) {
            const start = this.drag.start;
            this.drag = null;
            this.apply(start, {commit: false, note: 'Drag cancelled.'});
        }
        return true;
    }

    // Drag previews: the latest position wins; none is history until release.
    preview(next) {
        this.pendingPreview = next;
        if (this.previewing) return;
        this.previewing = true;
        this.previewDone = (async () => {
            while (this.pendingPreview) {
                const p = this.pendingPreview;
                this.pendingPreview = null;
                await this.apply(p, {commit: false});
            }
            this.previewing = false;
        })();
    }

    // Edit mode takes every key but the browser's own Cmd shortcuts.
    key(e) {
        if (this.mode !== 'edit') return false;
        const mod = e.ctrlKey || e.metaKey;
        if (e.metaKey && !'zyd'.includes(e.key.toLowerCase())) return false;
        if (mod && e.key.toLowerCase() === 'z') { e.preventDefault(); e.shiftKey ? this.redo() : this.undo(); return true; }
        if (mod && e.key.toLowerCase() === 'y') { e.preventDefault(); this.redo(); return true; }
        const el = this.element();
        if (!el) return true;
        const arrows = {ArrowLeft: [-1, 0], ArrowRight: [1, 0], ArrowUp: [0, -1], ArrowDown: [0, 1]};
        if (arrows[e.key]) {
            e.preventDefault();
            const [dx, dy] = arrows[e.key];
            this.geometry(el.id, e.shiftKey ? {width: Math.max(1, el.width + dx), height: Math.max(1, el.height + dy)}
                                            : {x: Math.max(0, el.x + dx), y: Math.max(0, el.y + dy)});
        } else if (e.key === 'Delete' || e.key === 'Backspace') { e.preventDefault(); this.remove(el.id); }
        else if (e.key === 'Escape') this.select(null);
        else if (e.key === ']') this.reorder(el.id, 1);
        else if (e.key === '[') this.reorder(el.id, -1);
        else if (mod && e.key.toLowerCase() === 'd') { e.preventDefault(); this.duplicate(el.id); }
        return true;
    }

    // Geometry belongs to the element the project places: an element inside
    // a parent moves and sizes with its root, and keeps the root's geometry.
    geometry(id, change) {
        const root = rootOf(this.project, id)?.id ?? id;
        return this.edit(p => {
            const r = p.elements.find(e => e.id === root);
            Object.assign(r, change);
            for (const e of subtree(p, root)) Object.assign(e, {x: r.x, y: r.y, width: r.width, height: r.height});
        }, `Placed ${root}.`);
    }
    remove(id) {
        const gone = new Set(subtree(this.project, id).map(e => e.id));
        if (gone.has(this.selected)) this.selected = null;
        return this.edit(p => { p.elements = p.elements.filter(e => !gone.has(e.id)); },
                         `Removed ${[...gone].join(', ')}.`);
    }
    // A root and everything inside it, copied under fresh ids.
    duplicate(id) {
        const root = rootOf(this.project, id) ?? this.element(id);
        const block = subtree(this.project, root.id), work = clone(this.project), names = {};
        const copies = block.map(e => {
            const copy = clone(e);
            copy.id = names[e.id] = nextId(work, e.op);
            if (copy.parent) copy.parent = names[copy.parent];
            copy.x = Math.min(this.project.viewport.columns - 1, copy.x + 2);
            copy.y = Math.min(this.project.viewport.rows - 1, copy.y + 1);
            work.elements.push(copy);
            return copy;
        });
        this.selected = names[id] ?? copies[0].id;
        const last = this.project.elements.findIndex(e => e.id === block.at(-1).id);
        return this.edit(p => p.elements.splice(last + 1, 0, ...copies), `Duplicated ${root.id} as ${copies[0].id}.`);
    }
    // Raise or lower a root with everything inside it, past the next root.
    reorder(id, by) {
        const root = rootOf(this.project, id)?.id ?? id;
        return this.edit(p => {
            const blocks = [];
            for (const e of p.elements) if (!e.parent) blocks.push(subtree(p, e.id));
            const i = blocks.findIndex(b => b[0].id === root), j = Math.max(0, Math.min(blocks.length - 1, i + by));
            const [b] = blocks.splice(i, 1);
            blocks.splice(j, 0, b);
            p.elements = blocks.flat();
        }, by > 0 ? `Raised ${root}.` : `Lowered ${root}.`);
    }

    // ---- import, export ----
    // A v1 project in the v1 schema's own shape opens in the catalog vocabulary,
    // unchanged; {stock: true} (the "as stock components" box) translates
    // its widgets to stock ops instead.
    async importText(text, {stock = this.importStock?.checked ?? false} = {}) {
        let result;
        try { result = importProject(text, starterFor(this.starters, this.help), {stock}); }
        catch (e) { this.message(`Import rejected: ${e.message}`, true); return {ok: false, error: e.message}; }
        this.selected = null;
        const catalog = isCatalog(result.project);
        const ok = await this.apply(result.project, {baseline: true,
            note: `Imported "${result.project.name}"${catalog ? ' in the catalog vocabulary' : ''}${result.warnings.length ? ` with ${result.warnings.length} note(s)` : ''}.`});
        if (ok) { this.warnings = result.warnings; this.renderPalette(); this.refresh(); }
        return {ok, warnings: result.warnings, rejected: this.rejected};
    }
    exportText() { return exportProject(this.project); }
    exportV1Text() { return exportV1(this.project); }
    newProject() {
        this.selected = null;
        return this.apply(createProject(), {note: 'New project.', baseline: true}).then(ok => { this.renderPalette(); this.refresh(); return ok; });
    }
    runActivation(id) {
        const command = activationCommand(this.project, id);
        if (!command || !this.scene) return;
        const r = this.scene.command(command);
        this.stage.paint();
        this.updateMirror();
        this.message(r.ok ? `Ran the activation of ${id}.` : `Activation of ${id}: ${r.error}`, !r.ok);
    }
    files(lang) {
        return generateFiles(this.project, lang, {help: this.help, loaderSource: this.data.sources?.['argand.mjs'] ?? ''});
    }

    // ---- layout ----
    // The palette: the registry's element ops, or in a catalog project the catalog
    // component kinds.
    renderPalette() {
        if (!this.paletteList) return;
        const inCatalog = isCatalog(this.project);
        const entries = inCatalog ? CATALOG_KINDS.map(k => ({op: k, ok: true, help: `The catalog ${k} component (catalog op ${catalogOpOf(k)}).`, starter: true, needs: []}))
                            : this.palette;
        this.paletteTitle.textContent = inCatalog ? `Catalog components (${entries.length})` : `Components (${entries.filter(p => p.ok).length} of ${entries.length})`;
        this.paletteList.replaceChildren(...entries.map(p => h('li', {}, h('button', {type: 'button', text: p.op, 'aria-disabled': String(!p.ok),
            title: p.ok ? `${p.help}${p.needs?.length ? ` Places ${p.needs.join(', ')} with it.` : p.starter && !inCatalog ? ' Starts from its catalogue look.' : ''}`
                        : `Needs more than fields: ${p.reason}`,
            onclick: () => p.ok ? this.place(p.op) : this.message(`${p.op} cannot be placed: ${p.reason}`, true)}))));
        // The stock effects, a list per family; none in a catalog project, whose vocabulary is another.
        const families = [...new Set(this.effects.map(e => e.family))];
        this.effectsTitle.textContent = inCatalog ? '' : `Effects (${this.effects.length})`;
        this.effectsList.replaceChildren(...(inCatalog ? [] : families.map(family => {
            const own = this.effects.filter(e => e.family === family);
            return h('li', {}, h('details', {}, h('summary', {text: `${family} (${own.length})`}),
                h('ul', {class: 'palette-list', 'aria-label': family}, ...own.map(e => h('li', {}, h('button', {type: 'button', text: e.name,
                    'data-family': family, title: `${e.op} with ${e.name}`, onclick: () => this.placeEffect(e)}))))));
        })));
    }

    build() {
        this.paletteList = h('ul', {class: 'palette-list', 'aria-label': 'Components'});
        this.paletteTitle = h('h2', {});
        this.effectsList = h('ul', {class: 'effect-families', 'aria-label': 'Stock effects'});
        this.effectsTitle = h('h2', {});
        this.layers = h('ul', {class: 'layers', 'aria-label': 'Layers, bottom to top'});
        const palette = h('nav', {class: 'palette', 'aria-label': 'Components and layers'}, this.paletteTitle, this.paletteList,
                          this.effectsTitle, this.effectsList,
                          h('h2', {text: 'Layers'}), this.layers);

        const stageFrame = h('div', {class: 'stage-frame'});
        this.stage = new Stage(stageFrame, {label: 'Workshop scene', pointer: (k, at, e) => this.pointer(k, at, e), key: e => this.key(e),
                                            typing: () => this.mode !== 'edit',
                                            onInput: () => this.updateMirror()});
        this.selection = h('div', {class: 'selection-box', hidden: true}, h('span', {class: 'tag'}), h('span', {class: 'handle'}));
        this.stage.overlay.append(this.selection);
        this.undoButton = h('button', {type: 'button', text: 'Undo', title: 'Undo (Ctrl/Cmd+Z)', onclick: () => this.undo()});
        this.redoButton = h('button', {type: 'button', text: 'Redo', title: 'Redo (Ctrl/Cmd+Shift+Z)', onclick: () => this.redo()});
        const modeButton = (mode, label) => h('button', {type: 'button', class: 'mode', 'aria-pressed': String(this.mode === mode), text: label,
                                                         dataset: {mode}, onclick: () => this.setMode(mode)});
        this.modeButtons = [modeButton('edit', 'Edit'), modeButton('interact', 'Interact')];
        const act = (label, f, title) => h('button', {type: 'button', text: label, title, onclick: () => { const e = this.element(); if (e) f(e.id); }});
        this.playButton = h('button', {type: 'button', class: 'play', text: 'Play', onclick: () => this.togglePlay()});
        this.timeLabel = h('output', {class: 'time'});
        const toolbar = h('div', {class: 'toolbar', role: 'toolbar', 'aria-label': 'Edit'},
                          this.undoButton, this.redoButton, h('span', {class: 'sep'}), ...this.modeButtons, h('span', {class: 'sep'}),
                          act('Duplicate', id => this.duplicate(id), 'Ctrl/Cmd+D'), act('Raise', id => this.reorder(id, 1), ']'),
                          act('Lower', id => this.reorder(id, -1), '['), act('Delete', id => this.remove(id), 'Delete'),
                          h('span', {class: 'sep'}), this.playButton, this.timeLabel);
        this.messages = h('p', {class: 'messages', role: 'status', 'aria-live': 'polite'});
        this.title = h('h1', {class: 'entry-title'});
        const viewer = h('main', {class: 'viewer', id: 'main'},
                         h('div', {class: 'viewer-head'}, h('div', {}, this.title,
                           h('p', {class: 'entry-meta', text: 'Edit: click to select, drag to move, drag the corner to resize; the arrows move and Shift+arrows resize. Interact: use the screen you made.'}))),
                         toolbar, stageFrame, this.messages, this.stage.status);

        this.elementPanel = h('div', {});
        this.projectPanel = h('div', {});
        this.codePanel = h('div', {});
        this.mirror = h('div', {class: 'mirror'});
        this.tabs = tabs('workshop', [['Element', this.elementPanel], ['Project', this.projectPanel], ['Code', this.codePanel],
                                      ['Scene', h('div', {}, h('p', {class: 'hint', text: 'The same screen in words.'}), this.mirror)]]);
        const inspector = h('aside', {class: 'inspector', 'aria-label': 'Inspector'}, this.tabs);
        $('#app').replaceChildren(appHeader('Workshop', 'Put a screen together and take it away as a program'),
                                  h('div', {class: 'workshop-layout'}, palette, viewer, inspector));
        this.stageFrame = stageFrame;
        new ResizeObserver(() => this.fit()).observe(stageFrame);
        document.addEventListener('keydown', e => {
            const t = e.target;
            if (t !== this.stage.input && t.matches?.('input,textarea,select')) return;
            if (t === this.stage.input) return;
            if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'z') { e.preventDefault(); e.shiftKey ? this.redo() : this.undo(); }
        });
    }

    setMode(mode) {
        this.mode = mode;
        for (const b of this.modeButtons) b.setAttribute('aria-pressed', String(b.dataset.mode === mode));
        this.refreshSelection();
        this.message(mode === 'edit' ? 'Edit: the pointer and the keys change the layout.' : 'Interact: the pointer and the keys go to the screen you made.');
    }

    message(text, error = false) {
        if (!this.messages) return;
        this.messages.textContent = text;
        this.messages.classList.toggle('error', error);
    }

    fit() {
        if (!this.project) return;
        const {columns, rows} = this.project.viewport;
        this.stage.cells.setCellWidth(fitCellWidth(this.stageFrame, columns, rows, {reserve: 250}));
        this.refreshSelection();
    }

    refresh() {
        if (!this.project) return;
        if (this.selected && !this.element()) this.selected = null;
        this.title.textContent = this.project.name;
        this.undoButton.disabled = !this.history.canUndo;
        this.redoButton.disabled = !this.history.canRedo;
        this.timeLabel.textContent = formatTime(this.scene?.time ?? 0);
        this.layers.replaceChildren(...[...this.project.elements].reverse().map(e => h('li', {},
            h('button', {type: 'button', class: 'layer', 'aria-current': String(e.id === this.selected),
                         text: `${e.parent ? '\u2514 ' : ''}${e.id}  ${e.op}${e.parent ? ` in ${e.parent}` : ''}`,
                         title: `${e.name}: ${e.x}, ${e.y}, ${e.width} × ${e.height}`, onclick: () => this.select(e.id)}))));
        this.refreshSelection();
        this.renderElement();
        this.renderProject();
        this.renderCode();
        this.updateMirror();
    }

    refreshSelection() {
        const e = this.element();
        const box = this.selection;
        if (!e || this.mode !== 'edit' || !this.stage.cells.w) { box.hidden = true; return; }
        const cw = this.stage.cells.w / this.stage.cells.dpr, ch = this.stage.cells.h / this.stage.cells.dpr;
        box.hidden = false;
        Object.assign(box.style, {left: `${e.x * cw}px`, top: `${e.y * ch}px`, width: `${e.width * cw}px`, height: `${e.height * ch}px`});
        box.querySelector('.tag').textContent = `${e.id} · ${e.width}×${e.height}`;
    }

    renderElement() {
        const e = this.element();
        if (!e) {
            this.elementPanel.replaceChildren(h('p', {class: 'hint', text: 'Nothing is selected. Click an element on the stage or in Layers, or place one from Components.'}));
            return;
        }
        const inCatalog = isCatalog(this.project);
        // A catalog element's fields are its catalog op's (the catalog vocabulary's
        // table), less what the project owns; its appearance folds into
        // materials as the v1 format does.
        const op = inCatalog ? this.catalogHelp.operations.find(o => o.op === catalogOpOf(e.op)) : this.elementOps.find(o => o.op === e.op);
        const owned = ['id', 'kind', 'x', 'y', 'width', 'height'];
        const fields = inCatalog ? (op?.fields ?? []).filter(f => !owned.includes(f.name)) : op?.fields ?? [];
        const root = rootOf(this.project, e.id);
        const number = (key, lo) => h('label', {}, key, h('input', {type: 'number', min: lo, value: root[key], step: 1,
            onchange: ev => { const v = Math.max(lo, Math.round(+ev.target.value)); this.geometry(e.id, {[key]: v}); }}));
        const common = inCatalog ? [] : this.help.commonElementFields.filter(f => f.name !== 'id' && f.name !== 'parent');
        const appearanceFields = [{name: 'foreground', type: 'integer', minimum: 0, maximum: 0xffffff, help: 'A 24-bit colour.'},
                                  {name: 'background', type: 'integer', minimum: 0, maximum: 0xffffff, help: 'A 24-bit colour.'},
                                  {name: 'opacity', type: 'number', minimum: 0, maximum: 1},
                                  {name: 'border', type: 'choice', choices: ['none', 'rounded', 'square', 'double', 'heavy']}];
        const activation = h('textarea', {class: 'json', rows: 3, spellcheck: false, 'aria-label': 'Activation commands'});
        activation.value = JSON.stringify(e.activation, null, 1);
        activation.addEventListener('change', () => {
            let v;
            try { v = JSON.parse(activation.value || '[]'); } catch (err) { this.message(`Activation: ${err.message}`, true); return; }
            this.edit(p => { p.elements.find(x => x.id === e.id).activation = v; }, `Activation of ${e.id} set.`);
        });
        this.elementPanel.replaceChildren(
            h('div', {class: 'panel-row'}, h('span', {class: 'caps', text: 'Element'}), h('code', {text: e.id})),
            h('p', {class: 'op-help'}, h('code', {text: e.op}), ` ${op?.help ?? ''}`),
            h('div', {class: 'field'}, h('label', {for: 'element-name', text: 'name'}),
              h('div', {class: 'field-control'}, h('input', {type: 'text', id: 'element-name', value: e.name,
                onchange: ev => this.edit(p => { p.elements.find(x => x.id === e.id).name = ev.target.value; }, 'Renamed.')}))),
            e.parent ? h('p', {class: 'hint', text: `It is inside ${e.parent}, which decides where it goes. Moving or resizing it moves ${root.id}.`}) : null,
            h('div', {class: 'geometry'}, number('x', 0), number('y', 0), number('width', 1), number('height', 1)),
            h('h3', {class: 'caps', text: 'Fields'}),
            fieldsForm([...fields, ...common], e.fields, (name, value) => this.edit(p => {
                const f = p.elements.find(x => x.id === e.id).fields;
                if (value === undefined) delete f[name]; else f[name] = value;
            }, `Set ${e.id}.${name}.`), inCatalog ? {elements: [], resources: [], callbacks: []} : this.context()),
            inCatalog ? h('h3', {class: 'caps', text: 'Appearance'}) : null,
            inCatalog ? fieldsForm(appearanceFields.filter(f => this.appearanceOf(e.op).includes(f.name)), e.appearance ?? {}, (name, value) => this.edit(p => {
                const x = p.elements.find(y => y.id === e.id);
                const a = {...(x.appearance ?? {})};
                if (value === undefined) delete a[name]; else a[name] = value;
                if (Object.keys(a).length) x.appearance = a; else delete x.appearance;
            }, `Set ${e.id} appearance ${name}.`), {}) : null,
            h('h3', {class: 'caps', text: 'Activation'}),
            h('p', {class: 'hint', text: inCatalog ? 'The catalogue’s commands that run together when somebody activates this part.'
                                             : 'Commands that run when the element raises "activated" (a trigger on /element/<id>/activated).'}),
            activation,
            inCatalog && e.activation.length ? h('button', {type: 'button', class: 'small', text: 'Run activation', onclick: () => this.runActivation(e.id)}) : null);
    }

    appearanceOf(kind) {
        const widget = !['window', 'emitter', 'field', 'text-transition', 'graph-node', 'area', 'indicator', 'mesh', 'surface', 'cell-art', 'stage-component'].includes(kind);
        return ['foreground', ...(widget || ['cell-art', 'stage-component'].includes(kind) ? ['background'] : []),
                ...(!['graph-node', 'indicator', 'text-transition', 'field'].includes(kind) ? ['opacity'] : []),
                ...(widget || ['area', 'window'].includes(kind) ? ['border'] : [])];
    }

    renderProject() {
        const p = this.project;
        const field = (label, input) => h('label', {}, label, input);
        const num = (value, lo, hi, apply) => h('input', {type: 'number', value, min: lo, max: hi, step: 1,
            onchange: e => apply(Math.max(lo, Math.min(hi, Math.round(+e.target.value))))});
        const json = (value, label, apply) => {
            const area = h('textarea', {class: 'json', rows: 4, spellcheck: false, 'aria-label': label});
            area.value = JSON.stringify(value, null, 1);
            area.addEventListener('change', () => {
                let v;
                try { v = JSON.parse(area.value); } catch (e) { this.message(`${label}: ${e.message}`, true); return; }
                apply(v);
            });
            return area;
        };
        const file = h('input', {type: 'file', accept: '.json,application/json', class: 'offscreen', id: 'import-file', 'aria-label': 'Import project file',
            onchange: async e => { const f = e.target.files?.[0]; if (f) await this.importText(await f.text()); e.target.value = ''; }});
        const inCatalog = isCatalog(p);
        this.importStock ??= h('input', {type: 'checkbox', id: 'import-stock'});
        this.projectPanel.replaceChildren(
            h('div', {class: 'toolbar'},
              h('button', {type: 'button', text: 'New', onclick: () => this.newProject()}),
              h('button', {type: 'button', text: 'Import…', onclick: () => file.click()}), file,
              h('button', {type: 'button', text: 'Export JSON', onclick: () => download(`${p.name || 'project'}.argand.json`, this.exportText())}),
              inCatalog ? h('button', {type: 'button', text: 'Export v1', title: 'Save it in the first form projects had (argand.project.v1)',
                                 onclick: () => download(`${p.name || 'project'}.v1.json`, this.exportV1Text())}) : null),
            h('label', {class: 'toggle', title: 'Open a v1 project with the SDK’s own components in place of the catalogue’s'},
              this.importStock, 'Import v1 projects as stock components'),
            inCatalog ? h('p', {class: 'hint', text: 'This project is in the first form projects had (argand.project.v1). Its elements and commands are the catalogue’s.'}) : null,
            h('h3', {class: 'caps', text: 'Project'}),
            h('div', {class: 'project-row'},
              field('name', h('input', {type: 'text', value: p.name, onchange: e => this.edit(n => { n.name = e.target.value; }, 'Renamed.')})),
              field('background', h('input', {type: 'text', value: p.background, spellcheck: false,
                onchange: e => this.edit(n => { n.background = e.target.value.trim(); }, 'Background set.')})),
              field('columns', num(p.viewport.columns, 4, 512, v => this.edit(n => { n.viewport.columns = v; }, 'Resized.'))),
              field('rows', num(p.viewport.rows, 2, 256, v => this.edit(n => { n.viewport.rows = v; }, 'Resized.'))),
              field('time (us)', num(p.timeUs, 0, 3600e6, v => this.edit(n => { n.timeUs = v; }, `Time ${formatTime(v)}.`))),
              field('seed', num(p.seed ?? 0, 0, 0xffffffff, v => this.edit(n => { n.seed = v; }, 'Seed set.')))),
            h('h3', {class: 'caps', text: inCatalog ? 'Catalog commands' : 'Scene commands'}),
            h('p', {class: 'hint', text: inCatalog ? 'Catalogue commands that run at the start, before the prompt and the elements are placed.'
                                             : 'Run before the elements: values, resources, style rules.'}),
            json(p.commands, 'Scene commands', v => this.edit(n => { n.commands = v; }, 'Commands set.')),
            h('h3', {class: 'caps', text: 'Timeline'}),
            h('p', {class: 'hint', text: '[{timeUs, command}] in time order; each runs when the scene reaches it.'}),
            json(p.timeline, 'Timeline', v => this.edit(n => { n.timeline = v; }, 'Timeline set.')),
            inCatalog ? h('h3', {class: 'caps', text: 'Prompt, final commands, resources'}) : null,
            inCatalog ? json(p.old, 'Catalog prompt and final commands', v => this.edit(n => { n.old = v; }, 'Catalog prompt set.')) : null,
            inCatalog && this.rejected?.length ? h('h3', {class: 'caps', text: `Not drawn yet (${this.rejected.length} catalog steps)`}) : null,
            inCatalog && this.rejected?.length ? h('p', {class: 'hint', text: 'The catalogue refuses these commands so far, so what they should draw is missing.'}) : null,
            inCatalog && this.rejected?.length ? h('ul', {class: 'hint rejected'}, this.rejected.map(r => h('li', {text: `step ${r.step} ${r.op}${r.owner ? ` (${r.owner})` : ''}: ${r.error}`}))) : null,
            this.warnings.length ? h('h3', {class: 'caps', text: 'Import notes'}) : null,
            this.warnings.length ? h('ul', {class: 'hint'}, this.warnings.map(w => h('li', {text: w}))) : null);
    }

    renderCode() {
        let files, error;
        try { files = this.files(this.language); } catch (e) { error = e.message; }
        const languages = h('div', {class: 'file-tabs', role: 'group', 'aria-label': 'Language'},
            LANGUAGES.map(([k, label]) => h('button', {type: 'button', class: 'small', 'aria-pressed': String(k === this.language),
                'aria-describedby': k === this.language && error ? 'workshop-export-error' : undefined, dataset: {language: k}, text: label,
                onclick: () => {
                    this.language = k;
                    this.file = null;
                    this.renderCode();
                    $(`[data-language="${k}"]`, this.codePanel).focus();
                }})));
        if (error) {
            this.codePanel.replaceChildren(languages, h('p', {class: 'field-error', id: 'workshop-export-error', text: error}));
            return;
        }
        const names = Object.keys(files);
        if (!names.includes(this.file)) this.file = names[0];
        const view = h('pre', {class: 'code', tabindex: 0, 'aria-label': this.file, text: files[this.file]});
        const needs = this.language === 'c' ? callbacksUsed(compileProject(this.project), this.help) : [];
        const warning = needs.length ? h('p', {class: 'field-error', role: 'note',
            text: `This project requires host callbacks (${needs.join(', ')}). Register them in the generated C program or remove the fields that use them.`}) : null;
        const extra = this.language === 'typescript'
            ? h('button', {type: 'button', class: 'small', text: 'Download argand.wasm',
                           onclick: () => download('argand.wasm', base64Bytes(this.data.wasm), 'application/wasm')}) : null;
        this.codePanel.replaceChildren(
            languages,
            ...(warning ? [warning] : []),
            h('div', {class: 'file-tabs', role: 'group', 'aria-label': 'Files'},
              names.map(n => h('button', {type: 'button', class: 'small', 'aria-pressed': String(n === this.file), text: n,
                                          onclick: () => { this.file = n; this.renderCode(); }}))),
            h('div', {class: 'toolbar'},
              h('button', {type: 'button', class: 'small', text: 'Copy', onclick: async e => { e.target.textContent = await copyText(files[this.file]) ? 'Copied' : 'Copy failed'; }}),
              h('button', {type: 'button', class: 'small', text: `Download ${this.file}`, onclick: () => download(this.file, files[this.file], 'text/plain')}),
              extra),
            view);
    }

    updateMirror() {
        if (!this.scene) return;
        let live = null;
        try { live = JSON.parse(this.scene.snapshot()).live; } catch { live = null; }
        const description = describeScene(this.scene.info(), live);
        renderMirror(this.mirror, description);
        this.stage.summary.textContent = summarize(description);
    }

    // Play animates the scene from the project's time; stopping rebuilds it there.
    togglePlay() {
        if (this.clock.playing) {
            this.clock.pause();
            this.playButton.textContent = 'Play';
            this.playButton.classList.remove('playing');
            this.apply(this.project, {commit: false});
        } else {
            this.clock.timeUs = this.scene.time;
            this.clock.play();
            this.playButton.textContent = 'Stop';
            this.playButton.classList.add('playing');
        }
    }

    tick(t) {
        if (!this.scene || this.previewing) return t;
        const r = this.scene.advance(t);
        if (!r.ok) { this.message(r.error, true); return t; }
        this.stage.paint();
        this.timeLabel.textContent = formatTime(t);
        return t;
    }
}

async function main() {
    const data = pageData();
    const module = await compileArgand(base64Bytes(data.wasm));
    const workshop = new Workshop(data, module);
    await workshop.init();
    window.workshop = {
        project: () => clone(workshop.project),
        apply: p => workshop.apply(p),
        place: op => workshop.place(op),
        select: id => workshop.select(id),
        undo: () => workshop.undo(),
        redo: () => workshop.redo(),
        exportText: () => workshop.exportText(),
        exportV1Text: () => workshop.exportV1Text(),
        importText: (text, options) => workshop.importText(text, options),
        newProject: () => workshop.newProject(),
        rejected: () => workshop.rejected ?? [],
        files: lang => workshop.files(lang),
        cells: () => workshop.stage.frame.tsv('raw'),
        history: () => ({at: workshop.history.at, length: workshop.history.items.length}),
        palette: () => workshop.palette,
        effects: () => workshop.effects.map(e => ({family: e.family, name: e.name, op: e.op})),
        tryEffect: (family, name) => workshop.tryEffect(family, name),
        placeEffect: (family, name) => workshop.placeEffect(workshop.effects.find(e => e.family === family && e.name === name)),
        settled: () => workshop.queue,
        cellRect: () => {
            const r = workshop.stage.canvas.getBoundingClientRect();
            return {left: r.left, top: r.top, cw: r.width / workshop.project.viewport.columns, ch: r.height / workshop.project.viewport.rows};
        },
        workshop,
    };
    document.body.dataset.ready = 'true';
}

main().catch(showFatal);
