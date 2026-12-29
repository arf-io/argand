// Copy, cut, paste and select all for a program drawn on a canvas.
//
// The browser's own events carry them, from its keys and from its menus, and
// an event asks nobody for permission. The page keeps a textarea for text.
// When the browser's menu opens over the canvas, or a finger is held on it,
// the textarea lies under the pointer with something selected in it, so that
// the menu offers Cut, Copy, Paste and Select all; what it then does goes to
// the program.
const HELD = '  ';              // what the textarea holds then; the first space is selected, so Select all can be seen
const MAC = /Mac|iPhone|iPad/.test(globalThis.navigator?.platform);  // the site's build reads this file too, and an older Node has no navigator

// 'copy', 'cut' or 'paste' for a key the browser answers with that event: a
// page must let it go by. Null for any other key.
export function browserChord(e) {
    const letter = e.key.toLowerCase(), command = MAC ? e.metaKey && !e.ctrlKey : e.ctrlKey && !e.metaKey;
    if (e.altKey) return null;
    if (letter === 'v' && e.ctrlKey !== e.metaKey) return 'paste';
    if (e.key === 'Insert' && e.shiftKey && !e.ctrlKey && !e.metaKey) return 'paste';
    return command && !e.shiftKey && (letter === 'c' ? 'copy' : letter === 'x' ? 'cut' : null) || null;
}

export class Clipboard {
    // ask(kind, keyed): tell the program to 'copy', 'cut' or select 'all'.
    //   It returns the text that was copied, null for none, or a promise of
    //   that. keyed says a key was pressed for it, and not a menu.
    // paste(text): a paste. active(): whether the keyboard is the program's.
    // cancel(): the browser's menu opened, and takes the press with it.
    // signal: an AbortSignal that ends all listening.
    constructor(canvas, field, {ask, paste, active = () => document.activeElement === field, cancel = () => {}, signal}) {
        Object.assign(this, {canvas, field, ask, paste, active, cancel, held: false, outgoing: null, chord: -1e9,
                             still: field.style.cssText});
        document.addEventListener('keydown', e => { if (browserChord(e)) this.chord = performance.now(); }, {capture: true, signal});
        for (const kind of ['copy', 'cut']) document.addEventListener(kind, e => this.copied(kind, e), {signal});
        document.addEventListener('paste', e => {
            if (!this.mine(e)) return;
            e.preventDefault();
            this.release();
            const text = e.clipboardData?.getData('text/plain');
            if (text) this.paste(text);
        }, {signal});
        field.addEventListener('select', () => {
            if (!this.held || field.selectionEnd - field.selectionStart < HELD.length) return;
            field.setSelectionRange(0, 1);
            this.ask('all', false);
        });
        canvas.addEventListener('contextmenu', e => e.preventDefault());
        field.addEventListener('contextmenu', e => { if (this.held) this.cancel(); else e.preventDefault(); });
        // The pointer over the textarea is the canvas's.
        for (const type of ['pointerdown', 'pointermove', 'pointerup', 'pointercancel', 'wheel'])
            field.addEventListener(type, e => {
                if (type === 'wheel') e.preventDefault();
                // A finger that is held moves a little.
                if (type !== 'pointerup' && (type !== 'pointermove' || e.pointerType !== 'touch')) this.release();
                canvas.dispatchEvent(new e.constructor(type, e));
            }, {passive: false});
    }

    // Text chosen elsewhere on the page is the browser's to copy.
    mine(e) {
        return e.target === this.field || (this.active() && (document.activeElement === this.field || !String(getSelection())));
    }

    copied(kind, e) {
        if (this.outgoing !== null) {               // put(), below
            e.clipboardData.setData('text/plain', this.outgoing);
            e.preventDefault();
            return;
        }
        if (!this.mine(e)) return;
        const text = this.ask(kind, performance.now() - this.chord < 1000);
        this.release();                             // else the browser copies what the textarea holds
        if (text instanceof Promise) { e.preventDefault(); this.later(text); }
        else if (text) { e.preventDefault(); e.clipboardData.setData('text/plain', text); }
    }

    // The program answers later. The clipboard is given the promise at once, while the key or the menu still counts.
    later(answer) {
        const failed = error => { if (error !== this.none) console.warn('not copied:', error); };
        this.none ??= new Error('nothing was selected');
        const text = answer.then(got => { if (!got) throw this.none; return got; });
        if (!navigator.clipboard) { text.then(got => { if (!this.put(got)) throw new Error('no clipboard here'); }).catch(failed); return; }
        if (!globalThis.ClipboardItem) { text.then(got => navigator.clipboard.writeText(got)).catch(failed); return; }
        const item = new ClipboardItem({'text/plain': text.then(got => new Blob([got], {type: 'text/plain'}))});
        navigator.clipboard.write([item]).catch(error => text.then(() => failed(error), failed));
    }

    // Text the program copied with a key the browser has no event for, or on
    // its own (a Copy button). False when the browser refuses it.
    put(text) {
        const before = document.activeElement, held = this.held, field = this.field;
        this.outgoing = text;
        field.value = HELD;
        field.focus({preventScroll: true});
        field.select();
        let done = false;
        try { done = document.execCommand('copy'); } catch { /* not in this browser */ }
        this.outgoing = null;
        if (held) field.setSelectionRange(0, 1); else field.value = '';
        if (before && before !== field) before.focus?.({preventScroll: true});
        if (done || !navigator.clipboard) return done;
        navigator.clipboard.writeText(text).catch(error => console.warn('not copied:', error));
        return true;
    }

    // Before the browser's menu or a held finger: e is the press.
    hold(e) {
        const {field} = this, size = 48;
        this.held = true;
        field.value = HELD;
        Object.assign(field.style, {left: '0', top: '0', width: `${size}px`, height: `${size}px`, fontSize: '16px', zIndex: '5', pointerEvents: 'auto', touchAction: 'none'});
        const at = field.getBoundingClientRect();
        field.style.left = `${e.clientX - at.left - size / 2}px`;
        field.style.top = `${e.clientY - at.top - size / 2}px`;
        field.focus({preventScroll: true});
        field.setSelectionRange(0, 1);
    }
    release() {
        if (!this.held) return;
        this.held = false;
        this.field.value = '';
        this.field.style.cssText = this.still;
    }
    // Whether a press opens the browser's menu: the secondary button, or a finger that may be held.
    static opens(e) { return e.button === 2 || e.pointerType === 'touch' || (MAC && e.button === 0 && e.ctrlKey); }

    // What an input event of the textarea typed. The textarea is empty after it.
    typed(e) {
        const text = this.held ? e.data ?? '' : this.field.value;
        this.release();
        this.field.value = '';
        return text;
    }
}
