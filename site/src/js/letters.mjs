// The size of the letters in a program that fills the window (the Gallery, Argand Stage). It is the visitor's choice, made
// in the bar under the program and kept by the browser, one for both programs. Nobody who has chosen nothing is asked:
// the letters are then as large as they are on a desk, or as small as it takes for the whole program to be in the window.
//
// A program has a least size, under which its parts lie over each other. Letters too large for that many of them in
// the window make the program larger than the window, never narrower than it can be: it is moved with two fingers, with a
// wheel that turns sideways, or by the bars at its edges. One finger stays the program's own.
export const SIZES = [
    {id: 'fitted', cell: 0},                        // the default
    {id: 'smallest', cell: 4}, {id: 'small', cell: 7}, {id: 'medium', cell: 9}, {id: 'large', cell: 12}, {id: 'largest', cell: 16},
];
const KEPT = 'argand-letters', HINT_MS = 6000;

// The cells of a window of width by height CSS pixels: cell is a cell's width (it is twice as high), 0 the one that fits.
// pixel is how many of the screen's go into one of the page's; a cell is a whole number of them, or its lines would blur.
export function cellsFor({width, height}, wanted, {cell, minColumns, minRows, maxColumns, maxRows}, pixel) {
    const whole = Math.min(cell, width / minColumns, height / minRows / 2), full = Math.max(width / maxColumns, height / maxRows / 2);
    const size = Math.max(2, wanted ? Math.round(wanted * pixel) : Math.floor(whole * pixel + 0.001), Math.ceil(full * pixel - 0.001)) / pixel;
    const fit = (room, each, least, most) => Math.min(most, Math.max(least, Math.floor(room / each + 0.001)));
    return {cell: size, columns: fit(width, size, minColumns, maxColumns), rows: fit(height, size * 2, minRows, maxRows)};
}

// Resolves when the stage has drawn this many more frames. Several may wait at once, and each is told in its turn: the
// stage is listened to once, for good, and what listened before goes on.
const waiting = new WeakMap();
export function drawn(stage, frames) {
    if (!waiting.has(stage)) {
        const before = stage.options.onframe;
        waiting.set(stage, new Set());
        stage.options.onframe = frame => {
            before?.(frame);
            for (const one of waiting.get(stage)) if (--one.frames <= 0) { waiting.get(stage).delete(one); one.resolve(); }
        };
    }
    return new Promise(resolve => { waiting.get(stage).add({frames, resolve}); });
}

export class Letters {
    // select: the control; hint: where it says what the choice did.
    constructor(select, hint) {
        this.select = select; this.hint = hint;
        let kept = null;
        try { kept = localStorage.getItem(KEPT); } catch { /* storage can be off: the choice holds for this visit */ }
        this.size = SIZES.find(size => size.id === kept) ?? SIZES[0];
        select.value = this.size.id;
        this.grid = this.grid.bind(this);
    }

    grid(el, least) { return cellsFor({width: el.clientWidth, height: el.clientHeight}, this.size.cell, least, window.devicePixelRatio || 1); }

    // stage runs in el.
    rule(stage, el) {
        this.el = el;
        this.select.addEventListener('change', async () => {
            this.hint.hidden = true;                                 // what it says is about the size before
            this.size = SIZES.find(size => size.id === this.select.value) ?? SIZES[0];
            try { localStorage.setItem(KEPT, this.size.id); } catch { /* as above */ }
            const middle = [(el.scrollLeft + el.clientWidth / 2) / el.scrollWidth, (el.scrollTop + el.clientHeight / 2) / el.scrollHeight];
            stage.canvas.focus({preventScroll: true});              // the keys are the program's again
            await drawn(stage, 2);
            // What was in the middle of the window stays there.
            el.scrollTo(middle[0] * el.scrollWidth - el.clientWidth / 2, middle[1] * el.scrollHeight - el.clientHeight / 2);
            this.say();
        });
        this.fingers(stage, el);
        drawn(stage, 2).then(() => { if (this.larger) this.say(); });
    }

    get larger() { return this.el.scrollWidth > this.el.clientWidth || this.el.scrollHeight > this.el.clientHeight; }

    say() {
        clearTimeout(this.saying);
        this.hint.textContent = !this.larger ? 'The whole program is in the window.' :
            matchMedia('(pointer: coarse)').matches ? 'Two fingers move it in the window.' : 'The bars at its edges move it in the window.';
        this.hint.hidden = false;
        this.saying = setTimeout(() => { this.hint.hidden = true; }, HINT_MS);
    }

    // Before the program hears of them: from the second finger on, until the last is lifted, they move the window over it.
    fingers(stage, el) {
        const down = new Map();
        let moving = false;
        const own = e => { if (moving) e.stopPropagation(); };
        el.addEventListener('pointerdown', e => {
            if (e.pointerType !== 'touch') return;
            down.set(e.pointerId, {x: e.clientX, y: e.clientY});
            if (down.size === 2 && this.larger) {
                stage.canvas.dispatchEvent(new PointerEvent('pointercancel'));      // what the first finger began, it did not mean
                moving = true;
                this.hint.hidden = true;
            }
            own(e);
        }, true);
        el.addEventListener('pointermove', e => {
            const was = down.get(e.pointerId);
            if (moving && was) el.scrollBy((was.x - e.clientX) / down.size, (was.y - e.clientY) / down.size);
            if (was) Object.assign(was, {x: e.clientX, y: e.clientY});
            own(e);
        }, true);
        for (const end of ['pointerup', 'pointercancel']) el.addEventListener(end, e => {
            if (!down.delete(e.pointerId)) return;
            own(e);
            if (!down.size) moving = false;
        }, true);
        el.addEventListener('wheel', e => {
            if (Math.abs(e.deltaX) <= Math.abs(e.deltaY) || el.scrollWidth <= el.clientWidth) return;
            el.scrollLeft += e.deltaMode === 1 ? e.deltaX * 30 : e.deltaX;
            e.preventDefault();
            e.stopPropagation();
        }, {capture: true, passive: false});
    }
}
