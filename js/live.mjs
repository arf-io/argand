// The SDK drawing in a documentation page: argand-play, compiled to WebAssembly, on a canvas.
//
//   <div data-live="look" data-looks="looks.json" data-look="equalizer">   one look of a component
//   <div data-live="play" data-args="orrery">                              a screen of the Gallery
//   <div data-live="studio">, <div data-live="gallery">                    a whole program
//
// and [data-component], a component's page, where the look, what it is drawn with and its colours are chosen, and the code
// beside the picture follows. What runs is the document that the code shows.
import {App, Stage, compile} from './host.mjs?v=00f42fd4e63c';
import {Files} from './files.mjs?v=a24d40c61dd9';
import {LANGUAGES, document as documentOf, withLook} from './program.mjs?v=524549ad6f4f';
import {highlight} from './highlight.mjs?v=d76c31261e43';

const $ = (selector, from = document) => from.querySelector(selector);
const $$ = (selector, from = document) => [...from.querySelectorAll(selector)];
const root = new URL(document.documentElement.dataset.root ?? '../../', location.href);
const VERSIONS = {"front":"bda9cab309af","gallery":"a176ad139027","studio":"5d6b2673f22e","play":"25c1cab7a733","parts":"8eede11d8f36"};
const programs = new Map(), fetched = new Map();
const once = (map, key, make) => { if (!map.has(key)) map.set(key, make()); return map.get(key); };
const program = name => once(programs, name, () => compile(new URL(`wasm/${name}.wasm${VERSIONS[name] ? `?v=${VERSIONS[name]}` : ''}`, root)));
const looksAt = url => once(fetched, url, () => fetch(url).then(r => { if (!r.ok) throw new Error(`${url}: ${r.status}`); return r.json(); }));

const STILL_US = 2600000;                           // a picture that stood this long has arrived: it is shown again
const MOST = 14;                                    // pictures that keep their program while they are out of sight
const running = [];                                 // the longest unseen first

class Picture {
    constructor(box) {
        this.box = box; this.stage = null; this.wanted = null; this.near = false; this.making = Promise.resolve();
        new IntersectionObserver(entries => {
            this.near = entries.at(-1).isIntersecting;
            if (this.near) this.start();
        }, {rootMargin: '400px'}).observe(box);
    }
    // {program, args, files, columns, rows, fps, replay}
    show(wanted) {
        this.wanted = wanted;
        if (wanted.columns) this.box.style.aspectRatio = `${wanted.columns} / ${wanted.rows * 2}`;
        this.drop();
        if (this.near) this.start();
    }
    drop() {
        this.stage?.stop();
        this.stage = null;
        const at = running.indexOf(this);
        if (at >= 0) running.splice(at, 1);
    }
    async app(wanted) {
        const files = new Files();
        for (const [path, text] of Object.entries(wanted.files ?? {})) files.set(path, text);
        return App.start(await program(wanted.program), {args: wanted.args ?? [], files, open: href => { location.href = href; }});
    }
    start() {
        const at = running.indexOf(this);
        if (at >= 0) { running.splice(at, 1); running.push(this); }
        if (this.stage || !this.wanted || this.starting === this.wanted) return;
        const wanted = this.starting = this.wanted;
        this.making = this.making.then(async () => {
            if (wanted !== this.wanted) return;
            try {
                const app = await this.app(wanted);
                if (wanted !== this.wanted) return;
                // A canvas of its own: what an earlier program drew, or listened to, is gone with it.
                const canvas = document.createElement('canvas'), old = $('canvas', this.box);
                for (const {name, value} of old.attributes) if (name !== 'style' && name !== 'width' && name !== 'height') canvas.setAttribute(name, value);
                old.replaceWith(canvas);
                let last = null, since = null, changes = 0, touched = false;
                for (const kind of ['pointerdown', 'keydown']) canvas.addEventListener(kind, () => { touched = true; });
                this.stage = new Stage(canvas, app, {
                    columns: wanted.columns, rows: wanted.rows, cell: wanted.cell, minColumns: wanted.minColumns, keys: 'focus', wheel: 'focus', tap: true, fps: wanted.fps ?? 0,
                    onframe: frame => {
                        const now = performance.now() * 1000;
                        if (frame !== last) { last = frame; since = now; changes++; return; }
                        if (!wanted.replay || touched || changes < 3 || now - since < STILL_US || this.again) return;
                        this.again = true;
                        this.app(wanted).then(next => { if (this.stage && wanted === this.wanted) { this.stage.show(next); changes = 0; } }).finally(() => { this.again = false; });
                    }});
                this.box.dataset.state = 'running';
                running.push(this);
                while (running.length > MOST) {
                    const far = running.find(p => !p.near);
                    if (!far) break;
                    far.drop();
                }
            } catch (error) {
                console.error(error);
                this.box.dataset.state = 'failed';
                const poster = $('.poster', this.box);
                if (poster) poster.textContent = `This did not start: ${error.message ?? error}`;
            } finally { if (this.starting === wanted) this.starting = null; }
            if (this.near && !this.stage && wanted !== this.wanted) this.start();
        });
    }
}

const ofLook = (look, shown = {}) => ({
    program: 'play', args: ['/scene.json'], files: {'/scene.json': documentOf({...look, steps: withLook(look.steps, shown)})},
    columns: look.columns, rows: look.rows, replay: true,
});

function live(box) {
    const picture = new Picture(box), {live: kind, args, looks, look: slug} = box.dataset;
    if (kind === 'look')
        looksAt(new URL(looks, location.href).href).then(({looks: all}) => {
            const look = all.find(l => l.slug === slug) ?? all[0];
            picture.show({...ofLook(look), fps: box.closest('.cx-tiles') ? 30 : 0});
        }).catch(error => console.error(error));
    else if (kind === 'scene') fetch(box.dataset.scene).then(r => r.text()).then(text => {
        const size = JSON.parse(text).size ?? [80, 24];
        picture.show({program: 'play', args: ['/scene.json'], files: {'/scene.json': text}, columns: size[0], rows: size[1], replay: true});
    }).catch(error => console.error(error));
    else picture.show({program: kind, args: args ? args.split(' ') : [], cell: 7, minColumns: 100});
}

function component(page) {
    const picture = new Picture($('.stage', page)), glyphs = $('[data-glyphs]', page), colors = $('[data-colors]', page), again = $('[data-again]', page);
    const buttons = $$('[data-pick]', page), note = $('[data-pack]', page);
    looksAt(new URL(page.dataset.component, location.href).href).then(({looks, palette}) => {
        let look = looks.find(l => `#${l.slug}` === location.hash) ?? looks[0];
        const shown = () => ({glyphs: glyphs.value, colors: colors.value === palette ? '' : colors.value, made: palette});
        const show = () => {
            for (const b of buttons) b.setAttribute('aria-pressed', String(b.dataset.pick === look.slug));
            picture.show(ofLook(look, shown()));
            const screen = {...look, steps: withLook(look.steps, shown())};
            for (const {id, colour, write} of LANGUAGES) {
                const code = $(`[data-code="${id}"] code`, page);
                if (code) code.innerHTML = highlight(write(screen), colour);
            }
            if (note) {
                note.hidden = !look.pack;
                if (look.pack) $('code', note).textContent = JSON.stringify({op: 'place', pack: look.pack, component: look.entry, id: look.entry});
            }
        };
        for (const b of buttons) b.addEventListener('click', () => {
            look = looks.find(l => l.slug === b.dataset.pick);
            history.replaceState(null, '', `#${look.slug}`);
            show();
        });
        for (const select of [glyphs, colors]) select.addEventListener('change', show);
        again.addEventListener('click', () => picture.show(ofLook(look, shown())));
        for (const control of [...buttons, glyphs, colors, again]) control.disabled = false;
        show();
    }).catch(error => console.error(error));
}

for (const page of $$('[data-component]')) component(page);
for (const box of $$('[data-live]')) live(box);
