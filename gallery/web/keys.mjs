// Which keys this page holds down, and where each of them is.
//
// The browser says where a key is by a name of its own (event.code). A
// program is told the letter that a US keyboard has there, in lower case, so
// that W, A, S and D are the same four keys on every layout.
const FIRST_NAMED = 0x110000;       // ARGAND_KEY_ESCAPE; a key without a letter is where it is
const PLACES = new Map(Object.entries({
    Space: ' ', Minus: '-', Equal: '=', BracketLeft: '[', BracketRight: ']', Backslash: '\\', Semicolon: ';', Quote: "'",
    Backquote: '`', Comma: ',', Period: '.', Slash: '/'}));

// ArgandKeyInput.place for a key; 0 for the number pad, a key that a US
// keyboard does not have and a keyboard on the screen.
export function keyPlace(code, key) {
    if (code.startsWith('Numpad')) return 0;
    if (key >= FIRST_NAMED) return key;
    const letter = /^(?:Key([A-Z])|Digit([0-9]))$/.exec(code);
    return (letter ? (letter[1] ?? letter[2]).toLowerCase() : PLACES.get(code) ?? '\0').codePointAt(0);
}

export class KeysHeld {
    constructor() { this.held = new Map(); }
    // The program was given this key. Returns its place.
    down(e, key) {
        const place = keyPlace(e.code, key);
        if (e.code) this.held.set(e.code, {key, place});
        return place;
    }
    // A key came up: the {key, place} of each key the program has to be told
    // of. A Mac says nothing of a key that comes up while Command is down, so
    // Command takes all of them with it.
    up(e) {
        if (e.key === 'Meta') return this.all();
        const was = this.held.get(e.code);
        this.held.delete(e.code);
        return was ? [was] : [];
    }
    all() {
        const every = [...this.held.values()];
        this.held.clear();
        return every;
    }
}
