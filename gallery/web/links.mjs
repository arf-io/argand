// The links of a program drawn on a canvas: where they are, the hand and the
// address when the pointer is over one, and a click that opens it.
//
// A program can put any address into a link, and so can whoever wrote what it
// shows. So a page opens web and mail addresses only, never one that would run
// a script here.
const OPENED = new Set(['http:', 'https:', 'mailto:']);

// The address as the browser reads it, or null for one a page does not open.
export function openable(address) {
    try {
        const url = new URL(address);
        return OPENED.has(url.protocol) ? url.href : null;
    } catch { return null; }
}

export function openAddress(href) {
    const a = Object.assign(document.createElement('a'), {href, rel: 'noopener noreferrer'});
    if (!href.startsWith('mailto:')) a.target = '_blank';
    a.click();
}

export class Links {
    // open(href) is called with an address that openable() let through.
    constructor(canvas, open = openAddress) { Object.assign(this, {canvas, open, rows: new Map(), pressed: null, shown: null}); }

    // The list a program gives (apps/kit/kit_page_links.h): a count, then the runs. Null leaves what is there.
    take(list) { if (list) this.read(list.subarray(2), list[0] | list[1] << 8); }
    // Runs of linked cells: column, row, columns and length as 16 bit numbers, low byte first, then the address.
    read(bytes, count) {
        const u16 = at => bytes[at] | bytes[at + 1] << 8, text = new TextDecoder();
        this.rows.clear();
        for (let at = 0; count-- > 0 && at + 8 <= bytes.length;) {
            const x = u16(at), y = u16(at + 2), columns = u16(at + 4), length = u16(at + 6);
            const address = text.decode(bytes.slice(at + 8, at + 8 + length));
            if (!this.rows.has(y)) this.rows.set(y, []);
            this.rows.get(y).push({x, end: x + columns, address});
            at += 8 + length;
        }
        if (this.shown) this.hover(this.shown);
    }
    at(p) { return this.rows.get(p.y)?.find(run => p.x >= run.x && p.x < run.end)?.address ?? null; }

    hover(p) {
        this.shown = {x: p.x, y: p.y};
        const address = this.at(p), href = address && openable(address);
        if ((this.canvas.title || '') !== (address ?? '')) this.canvas.title = address ?? '';
        this.canvas.style.cursor = href ? 'pointer' : '';
    }
    press(p, e) { this.pressed = e.button === 0 ? this.at(p) : null; }
    // A press and its release on one link open it.
    release(p) {
        const address = this.pressed, href = address && this.at(p) === address ? openable(address) : null;
        this.pressed = null;
        if (href) this.open(href);
        return !!href;
    }
}
