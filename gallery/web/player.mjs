// Scene documents as examples/scene-json/main.c plays them: an array of
// steps, or {size, timeUs, steps}. A step is a command (or an array of them,
// one transaction), {"advance": us}, an input step at the current time
// ({"move"|"press"|"release": [x, y]}, {"text"|"paste": "..."},
// {"key": "enter", "modifiers": ["shift"]} or {"key": code, "modifiers": bits},
// {"click": [x, y]}) or {"render": true}.
// An advance past the sample time cuts the script there; the scene then
// advances to the sample time. Input is routed through a frame rendered
// first, as the runner does.
import {BUTTON, POINTER} from './argand.mjs';

const INPUTS = ['move', 'press', 'release', 'text', 'paste', 'key'];
const isObject = v => v !== null && typeof v === 'object' && !Array.isArray(v);

// A document of catalog commands (catalog/scenes): the scene
// is created for that vocabulary with the document's seed.
export function catalogSeed(doc) {
    return !Array.isArray(doc) && doc.vocabulary === 'catalog' ? (typeof doc.seed === 'number' ? doc.seed : 2030) : null;
}
export function documentSteps(doc) { return Array.isArray(doc) ? doc : doc.steps; }
export function documentSize(doc) {
    return !Array.isArray(doc) && Array.isArray(doc.size) && doc.size.length === 2 ? doc.size : [80, 24];
}
// The runner's sample time: --time milliseconds, else the document's timeUs
// in whole milliseconds; null when neither is given.
export function sampleTimeUs(doc, timeMs) {
    if (timeMs != null) return timeMs * 1000;
    if (!Array.isArray(doc) && typeof doc.timeUs === 'number') return Math.trunc(doc.timeUs / 1000) * 1000;
    return null;
}

// Plays steps against a scene. run(limitUs) executes steps until an advance
// beyond limitUs (null runs them all) and stops in front of it; later
// calls continue from there, so a live view replays a scripted input on
// its own clock.
export class Playback {
    constructor(scene, doc) {
        this.scene = scene; this.steps = documentSteps(doc) ?? []; this.next = 0; this.held = 0; this.log = [];
        if (!Array.isArray(this.steps)) throw new TypeError('a scene document needs steps');
    }
    get done() { return this.next >= this.steps.length; }
    run(limitUs = null) {
        for (; this.next < this.steps.length; this.next++) {
            const step = this.steps[this.next];
            const advance = isObject(step) ? step.advance : undefined;
            if (advance !== undefined && limitUs !== null && advance > limitUs) break;
            const r = this.step(step);
            this.log.push(r);
        }
    }
    step(step) {
        const s = this.scene, plain = isObject(step) && step.op === undefined;
        if (isObject(step) && step.advance !== undefined) return s.advance(step.advance);
        const which = plain ? INPUTS.findIndex(k => step[k] !== undefined) : -1;
        if (which >= 0) return this.deliver(which, step[INPUTS[which]], step);
        if (plain && step.render !== undefined) { s.render(); return {ok: true, error: ''}; }
        if (isObject(step) && step.click !== undefined) {
            const [x, y] = step.click.map(v => Math.trunc(v));
            s.render();
            const down = s.pointer(POINTER.DOWN, x, y, BUTTON.PRIMARY, BUTTON.PRIMARY);
            return down.ok ? s.pointer(POINTER.UP, x, y, BUTTON.PRIMARY, 0) : down;
        }
        return s.command(step);
    }
    deliver(which, value, step) {
        const s = this.scene;
        if (which <= 2) {
            if (!Array.isArray(value) || value.length !== 2) return {ok: false, error: 'input position needs [column, row]'};
            const [x, y] = value.map(v => Math.trunc(v));
            if (which === 1) this.held |= BUTTON.PRIMARY;
            if (which === 2) this.held &= ~BUTTON.PRIMARY;
            return s.pointer(which, x, y, which ? BUTTON.PRIMARY : 0, this.held);
        }
        if (which <= 4) {
            if (typeof value !== 'string') return {ok: false, error: 'text input needs a string'};
            return s.text(value, {paste: which === 4});
        }
        if (typeof value === 'string') return s.command({op: 'key', key: value, ...(step.modifiers === undefined ? {} : {modifiers: step.modifiers})});
        return s.key(value >>> 0, typeof step.modifiers === 'number' ? step.modifiers >>> 0 : 0);
    }
}

// The runner's whole run: steps cut at the sample time, then the advance
// to it. Returns the playback (its log has one {ok, error} per step).
export function playDocument(scene, doc, {timeMs = null} = {}) {
    const sample = sampleTimeUs(doc, timeMs);
    const playback = new Playback(scene, doc);
    playback.run(sample);
    if (sample !== null) {
        const r = scene.advance(sample);
        if (!r.ok) playback.log.push(r);
    }
    return playback;
}
